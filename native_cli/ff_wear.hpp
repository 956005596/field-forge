// Optional creature damage pass. Included after coat's primitives.
#pragma once
#include <stdexcept>
namespace coat {
struct Wear {
    using Rail=std::pair<P,P>;
    struct Patch {
        bool web;
        std::vector<Rail> rails;
        P sample(float t,float u)const{
            int count=int(rails.size())-1;
            float f=sat(t)*count;
            int j=min(int(f),count-1);
            auto at=[&](int k){return mix(rails[k].first,rails[k].second,u);};
            return mix(at(j),at(j+1),f-j);
        }
    };
    std::vector<Patch> patches;
    std::vector<RGB> pixels;
    bool capture=false,web=false;
    P heart{},face{},offset{};
    void begin(int samples,P center,P head,uint32_t seed){
        patches.clear();
        pixels.assign(samples,RGB{});
        capture=true;
        heart=center;face=head;
        offset={float(seed%127),float((seed/127)%131)};
    }
    template<class F> void bind(int n,F rails){
        patches.push_back({web,{}});
        auto& samples=patches.back().rails;
        samples.reserve(n+1);
        for(int i=0;i<=n;i++)samples.push_back(rails(float(i)/n));
    }
    static float random(int x,int y){
        uint32_t h=uint32_t(x)*0xb5297a4du+uint32_t(y)*0x68e31da4u;
        h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x846ca68bu;h^=h>>16;
        return (h>>8)*(1.f/16777216.f);
    }
    static float noise(P p){
        int x=int(floorf(p.x)),y=int(floorf(p.y));
        float u=p.x-x,v=p.y-y;
        u=u*u*(3-2*u);v=v*v*(3-2*v);
        return mix(mix(random(x,y),random(x+1,y),u),mix(random(x,y+1),random(x+1,y+1),u),v);
    }
    // Irregular cellular boundaries in undeformed material coordinates.
    static float seam(P p){
        int x=int(floorf(p.x)),y=int(floorf(p.y));
        float d=4,e=4;
        for(int j=y-1;j<=y+1;j++)for(int i=x-1;i<=x+1;i++){
            float a=p.x-i-.1f-.8f*random(i,j),b=p.y-j-.1f-.8f*random(i+41,j-6);
            float q=a*a+b*b;
            e=min(e,max(q,d));d=min(d,q);
        }
        return sqrtf(e)-sqrtf(d);
    }
    RGB field(P p,bool wing)const{
        P q=p+offset;
        float large=noise(q*.019f),mid=noise(q*.054f),fine=noise(q*.16f);
        float chip=.5f*large+.33f*mid+.17f*fine;
        P warp=q+P{mid-.5f,noise(q*.043f)-.5f}*12+P{fine-.5f,noise(q*.21f)-.5f}*4;
        float gap=seam(warp*.022f);
        float fracture=sat(1.05f-4.7f*gap)*(.5f+.64f*large);
        float branch=sat(1.05f-3.7f*seam(warp*.043f))*sat((mid-.36f)*2.9f);
        // Only the membranes can perforate. Bone, eye and claw stay solid.
        float erosion=wing?sat(.45f+.37f*mid+.3f*large+.145f*fine):chip*.46f;
        P v=p-heart;
        float core=sat(1-P{v.x*.00264f,v.y*.00324f}.len());
        float order=sat(.03f+core*.87f+(chip-.5f)*.72f+.14f*(fine-.5f));
        // Leave a legible orbital and muzzle silhouette even at maximum wear.
        P head=p-face;
        float mask=sat((P{(head.x+22)*.78f,head.y*.98f}.len()-32)*.018f);
        float cracks=sat(max(fracture,branch*.83f))*(.34f+.66f*mask);
        return RGB(255*cracks,255*erosion,255*(.035f+order*.93f));
    }
    void shade(int target,unsigned id,float t,float u){
        const auto& p=patches[id];
        pixels[target]=field(p.sample(t,u),p.web);
    }
};
}
