// Frame-domain curves for native 2D creatures. Key times are frame indices,
// including a virtual end frame for loops. Positions are offsets in design units.
#pragma once
#include "ff_coat.hpp"
extern "C" {
#include "ff_json.h"
}
#include <cstring>
#include <stdexcept>
#include <string>

namespace motion {
using coat::P;
using J=const JVal*;
inline double number(J value,double lo,double hi,const char* label){
    if(!value||value->type!=J_NUM||value->u.num<lo||value->u.num>hi)
        throw std::runtime_error(label);
    return value->u.num;
}
inline int integer(J value,int lo,int hi,const char* label){
    double n=number(value,lo,hi,label);
    if(n!=std::floor(n))throw std::runtime_error(label);
    return int(n);
}

struct Channel {
    const char *name;
    int size;
    float lo,hi;
};
enum Target { Head, Shoulder, Hip, Hock, Near, Far, Rear, Tail, Mane,
              Roll, Reach, Ear, Blink, Jaw, Claw, Wing, Fan, Neck, Count };
constexpr Channel channels[]={
    {"head",2,-200,200},{"shoulder",2,-200,200},{"hip",2,-200,200},
    {"hock",2,-200,200},{"near_paw",2,-200,200},{"far_paw",2,-200,200},
    {"rear_paw",2,-200,200},{"tail",2,-150,150},{"mane",2,-70,70},
    {"roll",1,-30,30},{"reach",1,-.3f,.3f},{"ear",1,-.5f,1},
    {"blink",1,0,1},{"jaw",1,0,1},{"claw",1,-.25f,.55f},
    {"wing",2,-145,145},{"fan",1,-.65f,.45f},{"neck",2,-90,90}
};
static_assert(sizeof(channels)/sizeof(*channels)==Count);
using Pose=std::array<P,Count>;

struct Key {float frame; P value;};
struct Track {
    std::vector<Key> keys;
    static P slope(const Key &a,const Key &b){return (b.value-a.value)*(1/(b.frame-a.frame));}
    // Zero velocity at direction changes, harmonic means elsewhere. This
    // keeps lids and jaws within their limits even across a two-frame strike.
    static float join(float a,float b){return a*b<=0 ? 0 : 2*a*b/(a+b);}
    P tangent(size_t i,bool loop,float span)const{
        const size_t end=keys.size()-1;
        if(!loop&&(!i||i==end))return {};
        P a=i?slope(keys[i-1],keys[i]):slope(keys[end-1],keys[end]);
        P b=i!=end?slope(keys[i],keys[i+1]):slope(keys[0],keys[1]);
        return P{join(a.x,b.x),join(a.y,b.y)}*span;
    }
    P at(float frame,bool loop)const{
        if(keys.empty())return {};
        if(frame<=0)return keys.front().value;
        if(frame>=keys.back().frame)return keys.back().value;
        size_t i=1;
        while(keys[i].frame<frame)i++;
        const Key &l=keys[i-1],&r=keys[i];
        float span=r.frame-l.frame,t=(frame-l.frame)/span,s=1-t;
        return l.value*(s*s*(1+2*t))+r.value*(t*t*(1+2*s))+
            tangent(i-1,loop,span)*(s*s*t)-tangent(i,loop,span)*(s*t*t);
    }
};
struct Clip {
    int frames=1,fps=1,impact=-1;
    bool loop=false;
    float framing=1;
    std::array<Track,Count> tracks;
    Pose pose(float frame)const{
        Pose result{};
        for(int i=0;i<Count;i++)result[i]=tracks[i].at(frame,loop);
        return result;
    }
};
inline Clip parse(J spec,J tracks,float framing){
    Clip c;
    c.framing=framing;
    c.frames=integer(j_obj_get(spec,"frames"),2,96,"expected 2..96 frames");
    c.fps=integer(j_obj_get(spec,"fps"),1,60,"expected 1..60 fps");
    J loop=j_obj_get(spec,"loop");
    if(!loop||loop->type!=J_BOOL)throw std::runtime_error("expected loop boolean");
    c.loop=loop->u.b;
    if(auto hit=j_obj_get(spec,"impact_frame"))
        c.impact=integer(hit,0,c.frames-1,"invalid impact_frame");
    if(!tracks||tracks->type!=J_OBJ||!tracks->u.obj.count)
        throw std::runtime_error("expected named creature tracks");
    int end=c.frames-(c.loop?0:1);
    for(int j=0;j<tracks->u.obj.count;j++){
        auto [name,keys]=tracks->u.obj.pairs[j];
        int i=0;
        while(i<Count&&strcmp(name,channels[i].name))i++;
        if(i==Count)throw std::runtime_error(std::string("unknown motion target: ")+name);
        const auto &ch=channels[i];
        auto &dest=c.tracks[i].keys;
        if(!dest.empty()||j_arr_len(keys)<2||j_arr_len(keys)>end+1)
            throw std::runtime_error("duplicate or invalid track");
        for(int k=0;k<j_arr_len(keys);k++){
            J key=j_arr_get(keys,k);
            if(j_arr_len(key)!=1+ch.size)throw std::runtime_error("wrong key dimensions");
            float frame=integer(j_arr_get(key,0),0,end,"key outside clip");
            if(!dest.empty()&&frame<=dest.back().frame)throw std::runtime_error("key order");
            auto read=[&](int n){return float(number(j_arr_get(key,n),ch.lo,ch.hi,ch.name));};
            dest.push_back({frame,{read(1),ch.size==2?read(2):0.f}});
        }
        if(dest.front().frame!=0||dest.back().frame!=end)
            throw std::runtime_error(std::string("track must span clip: ")+name);
        if(c.loop&&(dest.front().value-dest.back().value).len()>1.e-5f)
            throw std::runtime_error("loop keys must meet");
    }
    return c;
}
inline Clip select(J bp,const char* anim,bool wolf){
    J tracks=j_obj_get(bp,"tracks"),anims=j_obj_get(bp,"animations");
    if((tracks&&tracks->type!=J_OBJ)||(anims&&anims->type!=J_OBJ))
        throw std::runtime_error("expected tracks and animations objects");
    int count=tracks?tracks->u.obj.count:0;
    if(count!=(anims?anims->u.obj.count:0))throw std::runtime_error("animation and track count mismatch");
    float framing=1;
    if(auto v=j_obj_get(bp,"motion_scale"))framing=float(number(v,.35,1,"motion_scale"));
    Clip result;
    bool found=!anim;
    for(int j=0;j<count;j++){
        auto [name,keys]=tracks->u.obj.pairs[j];
        Clip c=parse(j_obj_get(anims,name),keys,framing);
        for(int i=0;i<Count;++i){
            if(!c.tracks[i].keys.empty() && (wolf ? i>=Wing : (i==Mane||i==Ear)))
                throw std::runtime_error(std::string("unsupported motion target: ")+channels[i].name);
        }
        if(anim&&!strcmp(anim,name)){result=std::move(c);found=true;}
    }
    if(!found)throw std::runtime_error("no such animation");
    return result;
}
} // namespace motion
