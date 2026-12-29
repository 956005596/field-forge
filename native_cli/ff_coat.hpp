// Procedural, layered 2D surfaces. Cubic rails define geometry; per-sample
// strand coordinates follow the sweep even where the outline turns back.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#include <atomic>
#include <thread>
#include <system_error>
#include "ff_parallel.h"

namespace coat {
using std::min;
using std::max;
struct P {
    float x=0, y=0;
    P operator+(P p)const{return {x+p.x,y+p.y};}
    P operator-(P p)const{return {x-p.x,y-p.y};}
    P operator*(float t)const{return {x*t,y*t};}
    P normal()const{return P{-y,x}*(1.f/std::sqrt(x*x+y*y+1.e-9f));}
    float len()const{return std::sqrt(x*x+y*y);}
};
struct Curve {
    P a,b,c,d;
    P at(float t)const{
        float q=1-t;
        return a*(q*q*q)+b*(3*q*q*t)+c*(3*q*t*t)+d*(t*t*t);
    }
    P normal(float t)const{
        float q=1-t;
        return ((b-a)*(q*q)+(c-b)*(2*q*t)+(d-c)*(t*t)).normal();
    }
};
struct RGB {
    float r,g,b;
    RGB(float x,float y,float z):r(x),g(y),b(z){}
    RGB(unsigned c=0):r(c>>16&255),g(c>>8&255),b(c&255){}
    RGB operator+(RGB p)const{return {r+p.r,g+p.g,b+p.b};}
    RGB operator*(float t)const{return {r*t,g*t,b*t};}
};
template<class T> inline T mix(T x,T y,float t){return x*(1-t)+y*t;}
inline float sat(float x){return min(1.f,max(0.f,x));}
struct Coat {
    std::array<RGB,7> ramp;
    RGB aura;
    RGB at(float light)const{
        float u=sat(light)*6;
        int i=min(5,int(u));
        return mix(ramp[i],ramp[i+1],u-i);
    }
};
// Surface pass: XY is the projected normal in image space (+Y down).
// The third component distinguishes transmission, skin, metal and emission.
enum Finish : uint8_t { Web=8, Skin=104, Polished=160, Ember=255 };
struct Paint {
    RGB root, mid, tip;
    float relief,grain;
    Finish finish=Skin;
    float left=-.82f,right=.82f;
    Paint surface(Finish kind,float lo=-.82f,float hi=.82f)const{
        Paint m=*this;
        m.finish=kind;m.left=lo;m.right=hi;
        return m;
    }
    Paint(RGB c):root(c),mid(c),tip(c),relief(0),grain(0){}
    Paint(RGB a,RGB b,RGB c,float r=0,float g=0):root(a),mid(b),tip(c),relief(r),grain(g){}
    RGB shade(float t,float u)const{
        float q=t*2;
        RGB base=q<1?mix(root,mid,q):mix(mid,tip,q-1);
        if(!relief)return base;
        float x=u*2-1;
        float ridge=1-x*x;
        float band=0;
        if(grain){
            // Fine hairs form continuous striations, never white noise.
            float z=(u+.085f*t*(1-u))*grain;
            band=.048f*sinf(z)+.031f*sinf(z*2.71f+.4f)+.023f*sinf(z*4.34f);
        }
        // Broad shadow planes and a cool edge on overlapping tufts.
        float side=sat((x+.04f)*2.f);
        float edge=sat((-x-.68f)*3.f);
        return base*(1+relief*(.02f-.24f*side+ridge*band))+
               RGB(14,27,39)*(edge*relief);
    }
};
struct Vertex { P p; float t,u; };
} // namespace coat
#include "ff_wear.hpp"
namespace coat {
struct Film {
    Wear* wear=nullptr;
    int w,h;
    float scale;
    P offset{};
    std::vector<RGB> rgb,surface;
    std::vector<uint8_t> covered;
    // Shading is opaque at the supersample level. Binning by 16-row bands
    // preserves order while giving each worker exclusive output rows.
    static constexpr int band=16;
    struct Triangle {
        Vertex a,b,c;
        uint32_t material;
        int left,right,top,bottom;
    };
    bool reference;
    std::vector<Paint> materials;
    std::vector<Triangle> triangles;
    std::vector<std::vector<unsigned>> bins;
    Film(int width,int height,bool ref,bool relight=false):w(width),h(height),scale(width/640.f),
        rgb(w*h),surface(relight?w*h:0),covered(w*h),reference(ref),bins((h+band-1)/band){}
    void raster(const Triangle& tri,int y0,int y1){
        auto [a,b,c,mat,left,right,top,bottom]=tri;
        P ab=b.p-a.p,ac=c.p-a.p;
        float det=ab.x*ac.y-ab.y*ac.x;
        if(std::abs(det)<1.e-6f)return;
        float inv=1/det;
        const auto& paint=materials[mat];
        // One edge of each triangle always crosses between the sweep rails.
        // Derive its direction after posing, including reflections and rotation.
        P axis{};
        if(!surface.empty()){
            P across=a.t==b.t?ab:b.p-c.p;
            float width=across.len();
            axis=across*(1.f/max(2.f,width));
        }
        for(int y=max(top,y0);y<=min(bottom,y1);++y){
            float dy=y+.5f-a.p.y;
            for(int x=left;x<=right;++x){
                int i=y*w+x;
                if(!reference&&covered[i]){
                    // Most of the underlying torso is hidden by the mane.
                    // Skip eight previously shaded samples with one load.
                    if(right-x>=7){
                        uint64_t word;
                        std::memcpy(&word,&covered[i],sizeof word);
                        if(word==0x0101010101010101ULL)x+=7;
                    }
                    continue;
                }
                float dx=x+.5f-a.p.x;
                float s=(dx*ac.y-dy*ac.x)*inv, r=(dy*ab.x-dx*ab.y)*inv;
                if(s<-.00001f||r<-.00001f||s+r>1.00001f)continue;
                float u=a.u+s*(b.u-a.u)+r*(c.u-a.u);
                rgb[i]=paint.shade(a.t+s*(b.t-a.t)+r*(c.t-a.t),u);
                if(!surface.empty()){
                    P n=axis*(paint.left+u*(paint.right-paint.left));
                    surface[i]={128+127*n.x,128+127*n.y,float(paint.finish)};
                }
                if(wear)wear->shade(i,mat,a.t+s*(b.t-a.t)+r*(c.t-a.t),u);
                covered[i]=1;
            }
        }
    }
    void triangle(Vertex a,Vertex b,Vertex c){
        int left=max(0,int(ceilf(min({a.p.x,b.p.x,c.p.x})-.5f)));
        int right=min(w-1,int(max({a.p.x,b.p.x,c.p.x})-.5f));
        int top=max(0,int(ceilf(min({a.p.y,b.p.y,c.p.y})-.5f)));
        int bottom=min(h-1,int(max({a.p.y,b.p.y,c.p.y})-.5f));
        if(top>bottom||left>right)return;
        Triangle tri{a,b,c,uint32_t(materials.size()-1),left,right,top,bottom};
        if(reference){raster(tri,top,bottom);return;}
        for(int j=top/band;j<=bottom/band;++j)bins[j].push_back(triangles.size());
        triangles.push_back(tri);
    }
    void reset(){
        std::fill(rgb.begin(),rgb.end(),RGB{});
        std::fill(surface.begin(),surface.end(),RGB{});
        std::fill(covered.begin(),covered.end(),0);
        triangles.clear();
        materials.clear();
        for(auto& bin:bins)bin.clear();
    }
    void finish(){
        if(wear&&materials.size()!=wear->patches.size())throw std::runtime_error("incomplete rest surface");
        if(reference)return;
        std::atomic<unsigned> next{0};
        auto render=[&](){
            for(unsigned b=next++;b<bins.size();b=next++){
                const auto& list=bins[b];
                for(auto i=list.rbegin();i!=list.rend();++i)
                    raster(triangles[*i],b*band,b*band+band-1);
            }
        };
        std::vector<std::thread> workers;
        int threads=ff_thread_budget((h+127)/128);
        workers.reserve(threads-1);
        for(int i=1;i<threads;i++){
            try {workers.emplace_back([&](){ff_apply_low_cpu_qos();render();});}
            catch(const std::system_error&){break;}
        }
        render();
        for(auto& worker:workers)worker.join();
    }
    template<class Rails>
    void sweep(const Paint &m,int n,Rails rails){
        if(wear){
            if(wear->capture){wear->bind(n,rails);return;}
            if(materials.size()>=wear->patches.size())throw std::runtime_error("unmatched rest surface");
        }
        materials.push_back(m);
        Vertex prevL{},prevR{};
        for(int i=0;i<=n;++i){
            float t=float(i)/n;
            auto [l,r]=rails(t);
            Vertex a{l*scale+offset,t,0},b{r*scale+offset,t,1};
            if(i){
                triangle(prevL,prevR,a);
                triangle(prevR,b,a);
            }
            prevL=a;prevR=b;
        }
    }
    std::vector<uint8_t> resolve(bool pixel,const std::vector<RGB>& samples)const{
        bool quantize=pixel&&(&samples==&rgb);
        std::vector<uint8_t> rgba(w*h);
        for(int y=0;y<h;y+=2)for(int x=0;x<w;x+=2){
            int i=y*w+x,j=y*w+x*2;
            int count=covered[i]+covered[i+1]+covered[i+w]+covered[i+w+1];
            if(!count || (pixel&&count<2))continue;
            auto sum=samples[i]+samples[i+1]+samples[i+w]+samples[i+w+1];
            auto ch=[&](float v){
                float c=min(255.f,v/count);
                return uint8_t(quantize?int(c/8.22580645f+.5f)*255/31:int(c+.5f));
            };
            rgba[j]=ch(sum.r);rgba[j+1]=ch(sum.g);rgba[j+2]=ch(sum.b);
            rgba[j+3]=pixel?255:(count*255+2)/4;
        }
        return rgba;
    }
};
struct Brush {
    Film& film;
    Coat coat;
    uint32_t seed;
    float density,length;
    P origin{};
    P zoom{1,1};
    P pivot{},axis{1,0},flow{};
    P local(P p)const{return {origin.x+zoom.x*p.x,origin.y+zoom.y*p.y};}
    P world(P p)const{
        auto q=local(p);
        if(axis.y==0)return q;
        auto d=q-pivot;
        return pivot+P{d.x*axis.x-d.y*axis.y,d.x*axis.y+d.y*axis.x};
    }
    float rnd(){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return (seed>>8)*(1.f/16777216);}
    RGB f(float v)const{return coat.at(v);}
    void shape(Paint m,P a,P b,P c,P d,P e,P g){
        Curve l{world(a),world(b),world(c),world(d)},r{world(a),world(e),world(g),world(d)};
        film.sweep(m,26,[&](float t){return std::pair{l.at(t),r.at(t)};});
    }
    void oval(Paint m,P p,float rx,float ry,float tilt=0){
        P across{rx,tilt},up{-tilt*ry/rx,ry};
        film.sweep(m,32,[&](float t){
            float a=(t-.5f)*3.14159265f;
            P c=p+up*sinf(a),v=across*cosf(a);
            return std::pair{world(c-v),world(c+v)};
        });
    }
    // A cubic width profile permits round bulbs, blades and tapering cords.
    void stroke(Paint m,Curve c,float a,float b,float d,float e){
        int steps=std::clamp(int(((c.b-c.a).len()+(c.c-c.b).len()+(c.d-c.c).len())*.24f),5,40);
        film.sweep(m,steps,[&](float t){
            float q=1-t,rad=a*q*q*q+3*b*t*q*q+3*d*t*t*q+e*t*t*t;
            P p=c.at(t),v=c.normal(t)*rad;
            return std::pair{world(p-v),world(p+v)};
        });
    }
    void pen(Paint color,float w,P a,P b,P c,P d){
        stroke(color,{a,b,c,d},0,w,w,0);
    }
    void lock(Curve c,float w,float light,float tip=-1){
        c.d=c.c+(c.d-c.c)*length;
        if(flow.x||flow.y){
            // Bind roots to the skin. Longer locks receive more tip deflection.
            auto bend=flow*sat((c.d-c.a).len()/116.f);
            if(zoom.x<0)bend.x=-bend.x;
            c.c=c.c+bend*.45f;
            c.d=c.d+bend;
        }
        if(tip<0)tip=light-.17f;
        float root=light-.17f;
        stroke(Paint(f(root),f(light),f(tip),.88f,w*1.8f),c,w*.11f,w*1.54f,w*.74f,.02f);
        int n=int((w*.34f+1)*density);
        for(int i=0;i<n;i++){
            float k=(rnd()-.5f)*1.64f,off=k*w;
            float v=light-.19f*k+.13f*(rnd()-.5f);
            float a=.025f+rnd()*.28f;
            P end=c.d+(c.c-c.d)*((rnd()-.25f)*.62f)+c.normal(.95f)*(off*.29f);
            Curve strand{c.at(a)+c.normal(a)*off*.56f,
                         c.at(.4f)+c.normal(.4f)*off*1.1f,
                         c.at(.78f)+c.normal(.78f)*off*.67f,end};
            stroke(Paint(f(v-.15f),f(v),f(tip+.09f)),strand,0,.34f+rnd()*2.7f,.65f,0);
        }
    }
};
} // namespace coat
