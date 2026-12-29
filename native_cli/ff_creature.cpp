#include "ff_creature.h"
#include "ff_creature_motion.hpp"
extern "C" {
#include "ff_json.h"
#include "ff_png.h"
}
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <stdexcept>

namespace {
using namespace coat;
struct Rig {
    P head,shoulder,hip,nearPaw,farPaw,hock,rearPaw;
    float scale,spread,height;
};
struct Creature: Brush {
    Rig rig;
    motion::Pose delta{};
    P backFoot{};
    float val(motion::Target key)const{return delta[key].x;}
    void pose(const motion::Pose& p){
        delta=p;
        rig.head=rig.head+p[motion::Head];
        rig.shoulder=rig.shoulder+p[motion::Shoulder];
        rig.hip=rig.hip+p[motion::Hip];
        rig.hock=rig.hock+p[motion::Hock];
        rig.nearPaw=rig.nearPaw+p[motion::Near];
        rig.farPaw=rig.farPaw+p[motion::Far];
        rig.rearPaw=rig.rearPaw+p[motion::Rear];
        rig.scale*=1+val(motion::Reach);
    }
};
struct Wolf: Creature {
    void pose(const motion::Pose& p){
        backFoot=rig.hip+P{-141,176};
        Creature::pose(p);
    }
    P jawTip()const{return world({-45+9*val(motion::Jaw),98+43*val(motion::Jaw)});}

    RGB ink=0x050819, pearl=0xf7fffc;
    void tail(){
        P base=rig.hip+P{0,-25};
        // Tail controls are relative to the hip. Articulate from root to tip.
        P offset=delta[motion::Hip],sway=delta[motion::Tail];
        auto bend=[&](P point){
            float t=sat((206-point.y)/178.f);
            return point+offset+sway*(t*t*(3-2*t));
        };
        auto plume=[&](Curve c,float w,float light,float tip=-1.f){
            lock({bend(c.a),bend(c.b),bend(c.c),bend(c.d)},w,light,tip);
        };
        stroke({f(.2),f(.36),f(.67),1,55},{base,bend({597,214}),bend({604,103}),bend({497,86})},47,48,87,28);
        plume({base-offset,{561,302},{609,208},{616,155}},31,.32);
        plume({{489,220},{583,255},{624,142},{589,99}},41,.43);
        plume({{538,212},{603,161},{560,97},{515,82}},32,.57);
        plume({{461,191},{505,220},{574,168},{562,120}},36,.47);
        plume({{457,181},{492,189},{547,175},{531,125}},23,.4);
        plume({{535,172},{543,137},{479,149},{445,100}},26,.61,.86);
        plume({{586,154},{580,61},{465,134},{461,44}},38,.72,.96);
        plume({{549,145},{510,104},{449,137},{427,71}},18,.72,.86);
        plume({{587,167},{616,65},{507,112},{467,46}},21,.8,.95);
        plume({{555,98},{525,55},{460,98},{487,26}},29,.87,1);
        plume({{586,112},{557,55},{530,86},{508,41}},18,.91,.94);
        plume({{532,140},{478,111},{459,166},{425,107}},11,.71,.88);
        plume({{574,175},{616,146},{596,109},{599,73}},10,.68,.86);
        plume({{470,185},{518,202},{540,149},{508,134}},15,.49,.76);
        plume({{465,173},{494,189},{514,171},{514,152}},8,.45,.82);
        plume({{535,219},{579,204},{560,156},{536,149}},10,.58,.73);
        plume({{554,219},{607,188},{561,137},{610,110}},12,.55,.78);
        plume({{560,213},{614,186},{568,139},{612,98}},5,.65,.84);
        plume({{507,192},{592,142},{470,151},{428,73}},22,.64,.92);
        plume({{567,189},{580,111},{480,137},{455,68}},29,.72,.98);
        plume({{576,164},{562,93},{482,113},{467,59}},15,.88,.96);
        plume({{587,177},{621,128},{588,88},{613,76}},12,.66,.84);
    }
    void paw(P center,float k,float l){
        P savedOrigin=origin,savedZoom=zoom;
        origin=center;zoom={k,k};
        shape({f(l*.6f),f(l*.52f),f(.12)}, {-47,7},{-33,-46},{16,-62},{51,6},
              {-29,23},{32,28});
        for(int j:{0,3,1,2}){
            float side=j-1.5f;
            P p{side*24.f,5-6*std::abs(side)};
            P start=p+P{5-side*9,-31},end=p+P{-3,17};
            shape(ink,start,p+P{-20,-29},p+P{-28,23},end,p+P{19,-24},p+P{21,21});
            shape({f(l*.51f),f(l*.95f),f(l*.34f),.6f,35},start,p+P{-20,-27},p+P{-22,19},end,
                  p+P{18,-25},p+P{18,16});
            pen(f(l),2.4,p+P{-12,1},p+P{-15,-10},p+P{-3,-24},p+P{4,-26});
            P root=p+P{-7,7},tip=p+P{side*4-15,25-std::abs(side)*4};
            shape(f(.13),root+P{-2,-3},root+P{-11,0},tip+P{-3,-8},tip,
                  root+P{9,0},tip+P{12,-4});
            shape({f(.23f),f(.88f*l),f(1.1f*l)},root,root+P{-8,0},tip+P{-3,-7},tip,
                  root+P{7,2},tip+P{10,-4});
        }
        lock({{6,-47},{23,-26},{36,-34},{51,-11}},11,l*.76f,l*.58f);
        lock({{-1,-45},{-14,-22},{-30,-34},{-49,-11}},13,l*.82f,l*.68f);
        for(int i=-1;i<=1;i++){
            float x=i*22.f;
            lock({{x*.6f,-41},{x+4,-26},{x-6,-24},{x-8,-8}},7,l*.68f,l*.91f);
        }
        origin=savedOrigin;zoom=savedZoom;
    }
    void hind(){
        P hip=rig.hip,hock=rig.hock,foot=rig.rearPaw;
        P knee=hip+P{-13,43};
        stroke({f(.15),f(.27),f(.1),.9f,42},{knee,knee+P{14,22},hock+P{-30,-9},hock},44,33,28,15);
        stroke({f(.24),f(.32),f(.17),.7f,31},{hock+P{-4,-16},hock+P{9,8},foot+P{-17,-5},foot},18,17,15,24);
        oval({f(.57),f(.28),f(.1),.96f,45},hip,67,73,22);
        for(int i=0;i<5;i++){
            P p=hip+P{float(24-i*13),float(-52+i*15)};
            lock({p,p+P{50,27},p+P{30,60},p+P{65,77}},16,.53f-.068f*i);
        }
        lock({hip+P{5,12},hip+P{37,19},hock+P{-37,7},hock+P{-20,15}},17,.32);
        lock({hip+P{30,17},hock+P{-16,-26},hock+P{-5,-5},hock+P{23,-4}},18,.42);
        lock({hock,hock+P{21,15},foot+P{-7,-21},foot+P{23,-12}},12,.36);
        lock({hock+P{6,-6},foot+P{6,-20},foot+P{18,-18},foot+P{32,-6}},12,.49);
        paw(foot,.73,.55);
    }
    void front(P shoulder,P pawAt,bool near){
        float side=near?1.f:-1.f,l=near?.81f:.63f;
        P elbow=mix(shoulder,pawAt,.46f)+P{side*9,-6};
        if(near)elbow=elbow+P{64,-42}*val(motion::Claw);
        P wrist=pawAt+P{-19*side,-39};
        stroke({f(.17),f(l*.49f),f(.28f),.62f,33},
            {shoulder,elbow,wrist,pawAt},65,69,31,42);
        lock({shoulder,elbow+P{-30*side,-26},wrist+P{-30*side,-24},wrist+P{-15*side,21}},30,l*.66f,l*.88f);
        lock({elbow+P{-32*side,-14},wrist+P{-43*side,-35},wrist+P{-22*side,-24},wrist+P{-21*side,24}},15,l*.73f,l*.97f);
        lock({shoulder+P{20*side,-15},elbow+P{48*side,-25},wrist+P{8*side,-49},wrist+P{52*side,-34}},29,l*.74f,l*.96f);
        lock({shoulder+P{-11*side,12},elbow+P{53*side,1},wrist+P{6*side,-34},wrist+P{26*side,8}},24,l*.9f,l*.77f);
        lock({elbow+P{5*side,-19},wrist+P{4*side,-25},wrist+P{-29*side,-18},wrist+P{-11*side,25}},17,l,l*.77f);
        paw(pawAt,near?1.16f*(1+val(motion::Claw)):1.06f,l);
        lock({elbow+P{26*side,-1},wrist+P{25*side,-25},pawAt+P{7*side,-32},pawAt+P{41*side,-15}},14,l*.82f,l);
        lock({elbow+P{21*side,27},wrist+P{-7*side,2},pawAt+P{-22*side,-32},pawAt+P{-37*side,-9}},11,l*.86f,l);
        lock({wrist+P{7*side,-6},wrist+P{12*side,10},pawAt+P{-3*side,-32},pawAt+P{14*side,-20}},13,l*.78f,l*.9f);
    }
    void body(){
        P s=rig.shoulder,h=rig.hip;
        // Far hind foot sits in the occlusion under the ribs.
        P back=backFoot;
        stroke(f(.12),{h,h+P{-150,35},back+P{45,-18},back},55,41,24,22);
        paw(back,.77,.39);
        hind();
        stroke({f(.23),f(.36),f(.19),.9f,42},
             {s+P{-44,12},s+P{9,-12},h+P{-34,-10},h},107,135,60,58);
        for(int i=0;i<7;i++){
            P a=mix(s,h,.24f)+P{0,float(40-i*19)};
            lock({a,a+P{56,-17},a+P{54,45},a+P{118,43}},23,.29f+i*.055f);
        }
        lock({s+P{-14,-62},s+P{54,-121},h+P{-27,-57},h+P{13,-75}},19,.71);
        front(s+P{-185,15},rig.farPaw,false);
        oval({f(.47),f(.28),f(.05),.86f,43},s+P{-88,53},121,111);
        front(s,rig.nearPaw,true);
        // Deep bib with an ivory break under the jaw.
        for(float side:{-1.f,1.f}){
            for(int i=0;i<5;i++){
                P a=rig.head+P{side*(82-i*12),float(12-i*2)};
                lock({a,a+P{side*34,38},a+P{side*28,86},a+P{side*(29-i*10),float(115+i*6)}},
                     22,.43f+i*.063f,.49f+i*.077f);
            }
        }
    }
    void mantle(){
        lock({{-44,55},{-42,98},{10,108},{-13,161}},33,.21,.4);
        lock({{31,41},{56,110},{11,124},{-2,150}},27,.32,.56);
        lock({{-46,57},{-89,112},{-32,111},{-9,153}},23,.33,.59);
        lock({{49,65},{95,121},{19,95},{8,145}},21,.36,.53);
        oval({f(.49),f(.26),f(.12),.5f,52},{18,-40},139,122,-8);
        // Distinct light/shadow groups on the two sides of the neck.
        for(int side:{-1,1}){
            auto m=*this;
            m.zoom.x*=side;
            if(side<0){m.zoom.x*=.81f;m.zoom.y*=.89f;}
            m.lock({{47,-5},{151,-8},{115,109},{152,124}},43,.35,.25);
            m.lock({{44,-7},{118,14},{109,89},{111,142}},28,.49,.61);
            m.lock({{40,28},{94,43},{56,100},{49,149}},24,.47,.62);
            m.lock({{68,-40},{139,-30},{147,73},{189,83}},30,.31,.59);
            m.lock({{31,-40},{146,-56},{152,24},{213,24}},39,.42,.48);
            m.lock({{57,-52},{142,-74},{128,3},{199,1}},24,.55,.67);
            m.lock({{32,-62},{100,-126},{161,-67},{212,-93}},31,.55,.76);
            m.lock({{37,-53},{136,-119},{144,-38},{185,-47}},29,.61,.75);
            m.lock({{12,-52},{65,-125},{124,-98},{156,-143}},26,.77,.89);
        }
        lock({{89,-80},{140,-143},{213,-127},{272,-54}},32,.42,.39);
        lock({{115,-85},{163,-127},{216,-96},{289,-119}},15,.65,.84);
        lock({{122,-57},{225,-77},{198,15},{282,9}},31,.35,.64);
        lock({{107,-50},{196,-93},{225,-4},{249,-12}},22,.52,.59);
        lock({{96,-71},{145,-93},{199,-37},{239,-54}},21,.65,.85);
        lock({{-19,-60},{-18,-124},{53,-181},{142,-172}},49,.63,.86);
        lock({{79,-79},{157,-162},{186,-80},{264,-103}},23,.72,.87);
        lock({{72,-73},{197,-124},{154,-36},{246,-30}},22,.61,.86);
        lock({{70,-21},{177,-68},{176,78},{230,82}},24,.44,.73);
        lock({{116,3},{175,-10},{151,61},{199,81}},14,.66,.82);
        lock({{12,-77},{46,-171},{160,-127},{199,-173}},29,.66,.8);
        lock({{0,-70},{7,-152},{58,-192},{125,-200}},23,.81,.98);
        lock({{-46,-57},{-66,-112},{10,-147},{2,-181}},28,.66,.82);
        lock({{-11,-64},{-38,-123},{23,-148},{80,-176}},17,.82,.94);
        lock({{-32,-52},{-27,-111},{20,-86},{48,-135}},22,.47,.82);
        lock({{6,-50},{53,-148},{108,-97},{161,-137}},27,.55,.75);
    }
    void antler(int side){
        auto m=*this;
        m.origin=local({side*45.f,-69});
        m.zoom={zoom.x*side*rig.spread,zoom.y*rig.height*(side>0?1.f:.94f)};
        RGB teal=coat.aura;
        auto tine=[&](P a,P b,P c,P d,float width=5.4f){
            Curve arc{a,b,c,d};
            m.stroke(ink,arc,width+1,width*.79f+1,width*.38f+1,.4f);
            m.stroke({0x171733,0x59709c,teal,.92f,14},arc,width,width*.8f,width*.39f,0);
            m.stroke({f(.44),0xd4dbe9,pearl}, {a, b+P{-5,-2}, c+P{-2,-1},d},0,width*.21f,width*.1f,0);
            for(int i=1;i<5;i++){
                float t=i*.095f;
                P q=arc.at(t),v=arc.normal(t)*(width*(.87f-t));
                m.pen(f(.27),1,q-v,q+P{2,2},q+P{4,1},q+v);
            }
            m.pen(teal,2.1,arc.at(.57),arc.at(.72),arc.at(.86),d);
        };
        float bend=side>0?11:-5;
        // Child roots are sampled from the parent curve, not eyeballed offsets.
        Curve beam{{0,0},{27,-103},{154,-41},{154+bend,-162}};
        Curve fork{beam.at(.24f),{6,-106},{52,-98},{29,-165}};
        Curve crown{beam.at(.59f),{135,-103},{57,-139},{104,-192}};
        tine(crown.at(.33f),{128,-139},{144,-129},{145,-168});
        tine(fork.at(.48f),{54,-130},{38,-173},{75,-196});
        tine(beam.at(.66f),{131,-107},{161,-76},{167,-122});
        tine(beam.at(.43f),{76,-82},{70,-105},{59,-113});
        tine(crown.a,crown.b,crown.c,crown.d,10);
        tine(fork.a,fork.b,fork.c,fork.d,10);
        tine(beam.a,beam.b,beam.c,beam.d,15);
        m.stroke({f(.18),f(.44),f(.23),1},{{-2,1},{3,-15},{7,-28},{16,-37}},15,13,12,10);
        for(int j=0;j<3;j++){
            float y=-16-j*6,x=5+j*3;
            m.stroke({0x624333,0xffe4a2,0x91604b},{{x-11,y-6},{x-7,y},{x+6,y+5},{x+11,y+4}},1.1,2,2,1);
        }
    }
    void ear(){
        // A broad root narrowing to a swept tip with a recessed inner ear.
        shape({f(.1),f(.23),f(.57)},{39,-19},{25,-73},{82,-94},{101,-133},{102,-39},{94,-89});
        shape({ink,0x372442,ink},{57,-41},{46,-61},{85,-88},{93,-112},{81,-44},{92,-87});
        pen(f(.94),4,{45,-48},{48,-77},{82,-94},{101,-133});
        pen(f(.62),3,{98,-127},{100,-104},{98,-64},{75,-47});
        lock({{48,-34},{75,-46},{65,-58},{82,-83}},10,.55,.79);
        lock({{57,-32},{77,-46},{70,-50},{84,-65}},8,.4,.68);
    }
    void cheek(){
        lock({{27,35},{78,42},{83,102},{66,132}},32,.25,.51);
        lock({{23,55},{67,63},{74,84},{84,119}},23,.54,.82);
        lock({{26,41},{84,28},{97,89},{130,81}},28,.41,.59);
        lock({{48,13},{104,4},{110,56},{163,51}},34,.59,.37);
        lock({{36,-24},{84,-24},{116,16},{157,-4}},28,.47,.54);
        lock({{43,-18},{102,-34},{96,-15},{131,-50}},21,.54,.77);
        lock({{31,40},{68,34},{100,92},{108,103}},26,.73,.61);
        lock({{19,41},{79,33},{99,65},{143,65}},24,.78,.88);
        lock({{38,19},{95,18},{102,50},{131,44}},19,.54,.73);
        lock({{51,14},{103,1},{109,26},{152,18}},19,.76,.92);
        lock({{41,8},{74,-14},{105,-2},{122,-17}},19,.66,.73);
        lock({{31,45},{64,53},{64,79},{65,93}},16,.82,.93);
    }
    void eye(){
        // Dark orbital markings follow the brow and break into the cheek.
        shape({f(.22),ink,f(.13)},{8,35},{4,-19},{50,-12},{79,-52},{38,32},{72,-12});
        shape(ink,{11,22},{16,-1},{49,6},{64,-13},{32,31},{53,21});
        pen(f(.13),9,{14,26},{42,39},{64,2},{90,6});
        lock({{8,29},{31,42},{44,16},{73,18}},8,.63,.8);
        lock({{46,29},{71,12},{76,32},{93,25}},9,.76,.92);
        RGB glow=coat.aura;
        shape({glow*.8f,glow,glow*.62f},{12,23},{21,11},{38,10},{51,3},{38,31},{45,12});
        shape({glow,pearl,glow},{16,20},{26,11},{33,14},{44,7},{32,25},{42,12});
        oval(RGB(0x0f6772),{28,15},2.25f,4.2f);
        oval(pearl,{26,13},1.65f,1.2f);
        pen(ink,2.4,{11,19},{25,11},{39,12},{59,-3});
        pen(glow,1.9,{18,22},{39,24},{41,10},{54,6});
        pen(glow,2.4,{37,25},{50,23},{53,14},{61,13});
        pen(glow,1.3,{48,26},{54,24},{59,17},{65,18});
        if(float blink=val(motion::Blink);blink>0){
            // Upper lid closes over the iris without scaling the pupil.
            float y=28*blink;
            shape(ink,{9,22},{13,-4},{41,-1},{58,0},{18,9+y},{42,13+y});
            pen(f(.36),2,{10,20},{22,10+y*.65f},{36,12+y*.55f},{56,3});
        }
        lock({{4,5},{19,-32},{38,-5},{68,-42}},15,.4,.57);
        lock({{10,11},{18,-11},{39,-1},{50,-17}},5,.61,.75);
    }
    void muzzle(){
        // Three-quarter view. The far side of the jaw is foreshortened.
        float open=val(motion::Jaw);
        P shift{9*open,43*open};
        shape({f(.33),f(.6),f(.83)},{-62,85},P{-53,119}+shift*1.55f,P{-14,118}+shift,{40,62},
              {-21,23},{19,39});
        shape(ink,{-62,89},P{-45,103}+shift*1.56f,P{-15,100}+shift,{33,75},{-21,32},{29,56});
        if(open>.03f){
            // Hinge at the back of the cheek. The near lip covers the far
            // canine as the teeth come back together.
            float amount=sat(open*1.6f);
            P chin=P{-49,96}+shift;
            stroke({f(.33),f(.68),f(.81)},{{30,68},{9,87+open*24},{-15,95+open*47},chin},0,6*amount,11*amount,2*amount);
            shape({0x2a1123,0x60182c,0x2d1530},chin,chin+P{24,2},{20,88},{26,72},
                   {-56,84},{-8,81});
            shape({0x44142a,0x9c3447,0x3e112e},P{-49,94}+shift,P{-38,100}+shift,
                  P{-21,102}+shift*.72f,P{-7,83}+shift*.65f,P{-43,81}+shift,P{-14,76}+shift*.63f);
            auto tooth=[&](P at,float w,float amount){
                shape({0x9e8a92,0xfff2df,pearl},at,at+P{-w,1},at+P{-w*.48f,amount*.7f},
                      at+P{w*.18f,amount},at+P{w,0},at+P{w*.29f,amount*.54f});
            };
            float k=amount;
            tooth({-56,91},4*k,15*k);
            tooth({-15,84},8*k,30*k);
            tooth({1,81},4*k,15*k);
            for(int i=0;i<4;i++)tooth({-49.f+i*6.f,93.f-i*.67f},3.1f*k,6*k);
            tooth(P{-46,96}+shift,4*k,-12*k);
            tooth(P{-17,92}+shift*.78f,5*k,-10*k);
        }
        pen(f(.81),5,P{-55,99}+shift,P{-36,105}+shift,P{-15,103}+shift*.77f,P{-2,94}+shift*.53f);
        // Cheek flares run into the lips rather than ending in round pads.
        shape({f(.76),f(.96),f(.74)},{-50,96},{-41,19},{26,5},{76,31},{-2,95},{45,64});
        shape({f(.76),f(.86),f(.65)},{-63,90},{-92,69},{-69,27},{-48,23},{-36,82},{-32,48});
        lock({{-1,44},{32,13},{48,53},{87,28}},15,.86,.95);
        lock({{0,60},{21,34},{59,71},{82,51}},12,.65,.91);
        pen(f(.37),2,{-19,90},{-5,84},{16,82},{35,69});
        pen(f(.075),4,{-61,91},{-45,98},{-23,98},{17,82});
        // Long nasal ridge, shaded planes and a dark wet nose.
        shape({f(.26),f(.54),f(.79),.28f,8},{-18,-5},{-33,28},{-61,55},{-52,85},
              {3,31},{-1,70});
        shape({f(.49),f(.75),f(.91)},{-18,14},{-40,49},{-53,52},{-59,74},
              {-23,49},{-27,47});
        pen(f(.41),2.2,{-49,48},{-40,44},{-35,43},{-26,48});
        pen(f(.51),2,{-50,55},{-39,49},{-31,48},{-24,55});
        for(int i=0;i<3;i++){
            for(int j=0;j<3;j++)oval(f(.34f+.07f*j),{-17.f+6*j-4*i,64.f+5*i-2*j},.88,.78);
            pen(f(.74),.63f,{-4.f,66.f+i*4},{23,54},{43,59},{73,62.f+i*8});
        }
        shape({0x273452,0x0e152d,ink},{-47,94},{-57,91},{-80,73},{-52,67},
              {-15,80},{-18,60});
        pen(RGB(0x667ca1),4,{-66,73},{-60,68},{-30,64},{-29,73});
        pen(f(.93),1.8f,{-63,71},{-57,68},{-48,68},{-44,68});
        oval(ink,{-36,77},7.8,4.1,-3.3);
        oval(ink,{-61,78},4.2,3.5,1.2);
        pen(f(.49),1.5,{-43,78},{-40,72},{-32,72},{-30,74});
        pen(f(.29),1.6,{-52,75},{-50,80},{-53,88},{-47,92});
    }
    void face(){
        for(int side:{-1,1})antler(side);
        for(int side:{-1,1}){
            auto m=*this;
            m.origin=local({-9,0});
            m.zoom.x*=side<0?-.79f:1.08f;
            m.cheek();
            if(side<0){m.origin=local({-19,-2});m.zoom.y*=.87f;}
            float fold=val(motion::Ear);
            m.zoom.y*=1-.39f*fold;
            m.zoom.x*=1+.14f*fold;
            m.origin.y-=20.f*fold;
            m.ear();
        }
        oval({f(.4),f(.32),f(.15),.36f,40},{-7,-4},68,75,-6);
        for(int side:{-1,1}){
            auto m=*this;
            m.origin=local({-20,float(-4*side)});
            m.zoom.x*=side<0?-.81f:1.1f;
            for(int i=0;i<4;i++){
                float x=i*10.f;
                m.lock({{x,-6},{x+6,-49},{x+41,-62},{x+31,-84+7.f*i}},16,.54f-i*.07f,.66f);
            }
            m.eye();
        }
        lock({{-41,-25},{-41,-56},{-65,-25},{-86,-67}},10,.43,.64);
        lock({{28,-37},{52,-66},{56,-37},{83,-69}},10,.42,.58);
        lock({{-21,-10},{-36,-54},{-3,-94},{66,-122}},25,.41,.63);
        lock({{-21,-23},{-36,-48},{13,-78},{83,-88}},15,.48,.72);
        lock({{-16,5},{-24,-43},{-6,-82},{42,-115}},18,.59,.9);
        lock({{-20,1},{-42,-29},{-7,-70},{-11,-100}},10,.72,.97);
        P a{-16,-63},b{-21,-8};
        shape({f(.18),ink,f(.13)},a,{-23,-43},{-37,-32},b,{-10,-44},{-4,-32});
        shape({pearl,coat.aura,pearl},{-17,-54},{-18,-46},{-32,-34},{-21,-14},{-16,-43},{-7,-33});
        shape(RGB(0x086281),{-18,-43},{-22,-37},{-25,-34},{-20,-23},{-16,-33},{-16,-30});
        pen(coat.aura,1.75f,{-41,-46},{-34,-33},{-30,-30},{-25,-29});
        pen(coat.aura,1.75f,{-11,-29},{-3,-34},{0,-40},{5,-47});
        oval(pearl,{-20,-32},1.55f,3);
        muzzle();
    }
    void draw(){
        axis={1,0};
        tail();body();
        origin=rig.head;zoom={rig.scale,rig.scale};
        float angle=val(motion::Roll)*.01745329252f;
        pivot=origin;
        axis={cosf(angle),sinf(angle)};
        flow=delta[motion::Mane];
        mantle();
        flow={};
        face();
    }
};
#include "ff_dragon.hpp"
#include "ff_spider.hpp"
#include "ff_leviathan.hpp"
#include "ff_phoenix.hpp"
#include "ff_wraith.hpp"
#include "ff_mushroom.hpp"
#include "ff_fox.hpp"
#include "ff_bat.hpp"
#include "ff_sprout.hpp"
#include "ff_beetle.hpp"
#include "ff_slime.hpp"
#include "ff_crag.hpp"
#include "ff_bloodbat.hpp"
#include "ff_thunderbird.hpp"
#include "ff_eldertree.hpp"
using J=const JVal*;
J get(J obj,const char* key){
    auto v=j_obj_get(obj,key);
    if(!v)throw std::runtime_error(key);
    return v;
}
void expect(J obj,const char* key,const char* str){
    if(strcmp(j_str(get(obj,key),""),str))throw std::runtime_error(key);
}
float scalar(J j,float lo,float hi,const char *label){
    double v=j_num(j,lo-1);
    if(!(v>=lo&&v<=hi))throw std::runtime_error(label);
    return float(v);
}
P point(J sk,const char* key){
    auto p=get(sk,key);
    if(j_arr_len(p)!=2)throw std::runtime_error(key);
    return {scalar(j_arr_get(p,0),0,640,key),scalar(j_arr_get(p,1),0,512,key)};
}
RGB color(J j){
    auto s=j_str(j,"");
    if(strlen(s)!=7||s[0]!='#'||strspn(s+1,"abcdefABCDEF0123456789")!=6)
        throw std::runtime_error("color");
    return RGB(strtoul(s+1,nullptr,16));
}
enum class Species { Wolf, Dragon, Mushroom, Fox, Bat, Sprout, Beetle, Slime, Spider, Leviathan, Phoenix, Wraith, Crag, Bloodbat, Thunderbird, Eldertree };
Species speciesOf(J bp){
    const char* tag=j_str(get(bp,"creature"),"");
    if(!strcmp(tag,"wolf"))return Species::Wolf;
    if(!strcmp(tag,"dragon"))return Species::Dragon;
    if(!strcmp(tag,"spider"))return Species::Spider;
    if(!strcmp(tag,"leviathan"))return Species::Leviathan;
    if(!strcmp(tag,"phoenix"))return Species::Phoenix;
    if(!strcmp(tag,"slime"))return Species::Slime;
    if(!strcmp(tag,"beetle"))return Species::Beetle;
    if(!strcmp(tag,"sprout"))return Species::Sprout;
    if(!strcmp(tag,"bat"))return Species::Bat;
    if(!strcmp(tag,"fox"))return Species::Fox;
    if(!strcmp(tag,"mushroom"))return Species::Mushroom;
    if(!strcmp(tag,"wraith"))return Species::Wraith;
    if(!strcmp(tag,"crag"))return Species::Crag;
    if(!strcmp(tag,"bloodbat"))return Species::Bloodbat;
    if(!strcmp(tag,"thunderbird"))return Species::Thunderbird;
    if(!strcmp(tag,"eldertree"))return Species::Eldertree;
    throw std::runtime_error("creature");
}
Creature readModel(Film& film,J bp,Species species){
    bool fur=species==Species::Wolf;
    expect(bp,"rig","declarative");
    if(j_obj_get(bp,"rows")||j_obj_get(bp,"image")||j_obj_get(bp,"texture"))
        throw std::runtime_error("creature does not accept image inputs");
    const char* surface=fur?"fur":"scales";
    J m=get(bp,"materials"),skin=get(bp,surface),crest=get(bp,fur?"antlers":"crest"),s=get(bp,"skeleton");
    Coat coat;coat.aura=color(get(m,"aura"));
    J palette=get(m,surface);
    if(j_arr_len(palette)!=7)throw std::runtime_error(fur?"materials.fur":"materials.scales");
    for(int i=0;i<7;i++)coat.ramp[i]=color(j_arr_get(palette,i));
    double seed=j_num(get(bp,"seed"),0);
    if(seed<1||seed>16777215||seed!=std::floor(seed))throw std::runtime_error("seed");
    return {{film,coat,uint32_t(seed),
             scalar(get(skin,"density"),0,3,"density"),scalar(get(skin,"length"),.5,1.4,"length")},
            {point(s,"head"),point(s,"shoulder"),point(s,"hip"),point(s,"near_paw"),
             point(s,"far_paw"),point(s,"hock"),point(s,"rear_paw"),
             scalar(get(s,"head_scale"),.7,1.2,"head_scale"),
             scalar(get(crest,"spread"),.25,1.2,"spread"),scalar(get(crest,"height"),.25,1.2,"height")}};
}

struct Bounds{
    int x0,y0,x1=-1,y1=-1;
    Bounds(int w,int h):x0(w),y0(h){}
    void include(int x,int y){
        x0=min(x0,x);x1=max(x1,x);y0=min(y0,y);y1=max(y1,y);
    }
    bool edge(int w,int h)const{return x0==0||y0==0||x1==w-1||y1==h-1;}
    void print()const{printf("[%d,%d,%d,%d]",x0,y0,x1-x0+1,y1-y0+1);}
};
struct Frame {
    int index;
    Bounds box;
    P head,jaw,paw,wrist,tail,chest{},hip{};
};
void xy(P p){printf("[%.3f,%.3f]",p.x,p.y);}
int parseInt(const char* arg,int low,int high){
    char *end=nullptr;
    long v=strtol(arg,&end,10);
    if(end==arg||*end||v<low||v>high)throw std::runtime_error("invalid size or frame");
    return int(v);
}
}
int ff_creature_command(int argc,char** argv){
    try{
        const char *out=nullptr,*anim=nullptr,*motionFile=nullptr,*surface=nullptr,*wearPath=nullptr;
        int width=640,index=-1;
        bool pixel=false,reference=false;
        for(int i=3;i<argc;i++){
            if(!strcmp(argv[i],"--out")&&i+1<argc)out=argv[++i];
            else if(!strcmp(argv[i],"--wear")&&i+1<argc)wearPath=argv[++i];
            else if(!strcmp(argv[i],"--surface")&&i+1<argc)surface=argv[++i];
            else if(!strcmp(argv[i],"--size")&&i+1<argc)width=parseInt(argv[++i],64,1280);
            else if(!strcmp(argv[i],"--motion")&&i+1<argc)motionFile=argv[++i];
            else if(!strcmp(argv[i],"--frame")&&i+1<argc)index=parseInt(argv[++i],0,95);
            else if(!strcmp(argv[i],"--anim")&&i+1<argc)anim=argv[++i];
            else if(!strcmp(argv[i],"--pixel"))pixel=true;
            else if(!strcmp(argv[i],"--reference"))reference=true;
            else throw std::runtime_error("unexpected argument");
        }
        if(!out)throw std::runtime_error("expected creature <file> --out <png>");
        if(wearPath&&(!strcmp(out,wearPath)||(surface&&!strcmp(surface,wearPath))))throw std::runtime_error("wear must use a distinct path");
        if(surface&&!strcmp(out,surface))throw std::runtime_error("surface and color outputs must differ");
        std::unique_ptr<JVal,decltype(&j_free)> bp(j_parse_file(argv[2]),j_free);
        if(!bp)throw std::runtime_error("invalid creature JSON");
        if(motionFile&&!anim)throw std::runtime_error("--motion requires --anim");
        std::unique_ptr<JVal,decltype(&j_free)> source(motionFile?j_parse_file(motionFile):nullptr,j_free);
        if(motionFile&&!source)throw std::runtime_error("invalid motion JSON");
        const Species species=speciesOf(bp.get());
        const bool dragon=species==Species::Dragon,wolf=species==Species::Wolf;
        auto clip=motion::select(source?source.get():bp.get(),anim,wolf);
        if(index>=0&&(!anim||index>=clip.frames))throw std::runtime_error("--frame outside selected clip");
        using Clock=std::chrono::steady_clock;
        auto start=Clock::now();
        int height=(width*4+2)/5, count=index<0?clip.frames:1;
        int cols=min({8,count,4096/width}), rows=(count+cols-1)/cols;
        int w=width*cols,h=height*rows;
        if(h>4096)throw std::runtime_error("atlas exceeds 4096px; reduce --size or use --frame");
        std::vector<uint8_t> atlas(w*h*4),normals(surface?w*h*4:0);
        std::vector<uint8_t> damage(wearPath?w*h*4:0);
        Wear wear;
        std::vector<Frame> frames;
        Bounds bounds(w,h);
        bool edge=false;
        Film film(width*2,height*2,reference,surface!=nullptr);
        film.scale*=clip.framing;
        film.offset=P{float(width),float(height)}*(1-clip.framing);
        auto project=[&](P q){return (q*film.scale+film.offset)*.5f;};
        const Creature model=readModel(film,bp.get(),species);
        RGB wing,metal;
        float span=1,depth=1;
        if(dragon){
            J materials=get(bp.get(),"materials");
            wing=color(get(materials,"membrane"));
            metal=color(get(materials,"metal"));
            J wings=get(bp.get(),"wings");
            span=scalar(get(wings,"span"),.6,1.4,"wings.span");
            depth=scalar(get(wings,"depth"),.6,1.4,"wings.depth");
        }
        for(int i=0;i<count;++i){
            int frame=index<0?i:index;
            if(i)film.reset();
            Frame record{frame,Bounds(width,height),{},{},{},{},{}};
            const auto pose=clip.pose(frame);
            auto draw=[&](auto& actor){
                if(wearPath){
                    // Capture each primitive before joint motion. A pose may
                    // change its tessellation, but its rail parameters persist.
                    film.wear=&wear;
                    wear.begin(film.w*film.h,model.rig.shoulder,model.rig.head,model.seed);
                    auto rest=actor;
                    motion::Pose neutral{};
                    neutral[motion::Blink]=pose[motion::Blink];
                    if(wolf)neutral[motion::Jaw]=pose[motion::Jaw];
                    rest.pose(neutral);
                    rest.draw();
                    wear.capture=false;
                }
                actor.pose(pose);
                actor.draw();
                record.head=project(actor.rig.head);
                record.jaw=project(actor.jawTip());
                record.paw=project(actor.rig.nearPaw);
                record.chest=project(actor.rig.shoulder);
                record.hip=project(actor.rig.hip);
            };
            switch(species){
            case Species::Dragon:{
                Dragon actor{model,wing,metal,span,depth};
                draw(actor);
                record.wrist=project(actor.wrist);
                record.tail=project(actor.tailTip);
                break;
            }
            case Species::Wolf:{ Wolf actor{model};draw(actor);break; }
            case Species::Slime:{ Slime actor{model};draw(actor);break; }
            case Species::Beetle:{ Beetle actor{model};draw(actor);break; }
            case Species::Sprout:{ Sprout actor{model};draw(actor);break; }
            case Species::Bat:{ Bat actor{model};draw(actor);break; }
            case Species::Fox:{ Fox actor{model};draw(actor);break; }
            case Species::Mushroom:{ Mushroom actor{model};draw(actor);break; }
            case Species::Spider:{ Spider actor{model};draw(actor);break; }
            case Species::Leviathan:{ Leviathan actor{model};draw(actor);break; }
            case Species::Phoenix:{ Phoenix actor{model};draw(actor);break; }
            case Species::Crag:{ Crag actor{model};draw(actor);break; }
            case Species::Bloodbat:{ Bloodbat actor{model};draw(actor);break; }
            case Species::Thunderbird:{ Thunderbird actor{model};draw(actor);break; }
            case Species::Eldertree:{ Eldertree actor{model};draw(actor);break; }
            case Species::Wraith:{ Wraith actor{model};draw(actor);break; }
            }
            film.finish();
            auto data=film.resolve(pixel,film.rgb);
            std::vector<uint8_t> map;
            if(surface)map=film.resolve(pixel,film.surface);
            std::vector<uint8_t> wearData;
            if(wearPath)wearData=film.resolve(pixel,wear.pixels);
            auto &box=record.box;
            int ox=i%cols*width,oy=i/cols*height;
            for(int y=0;y<height;y++){
                auto line=&data[y*width*4];
                int offset=((oy+y)*w+ox)*4;
                memcpy(&atlas[offset],line,width*4);
                if(wearPath)memcpy(&damage[offset],&wearData[y*width*4],width*4);
                if(surface)memcpy(&normals[offset],&map[y*width*4],width*4);
                for(int x=0;x<width;x++)if(line[x*4+3])box.include(x,y);
            }
            if(box.x1<0)throw std::runtime_error("empty frame");
            bounds.include(ox+box.x0,oy+box.y0);
            bounds.include(ox+box.x1,oy+box.y1);
            edge|=box.edge(width,height);
            frames.push_back(record);
        }
        auto done=Clock::now();
        auto save=reference?ff_write_png_rgba:ff_write_png_rgba_fast;
        if(save(out,atlas.data(),w,h))throw std::runtime_error("PNG write failed");
        if(wearPath&&save(wearPath,damage.data(),w,h))throw std::runtime_error("wear PNG write failed");
        if(surface&&save(surface,normals.data(),w,h))throw std::runtime_error("surface PNG write failed");
        auto end=Clock::now();
        printf("{\"ok\":true,\"width\":%d,\"height\":%d,\"content_xywh\":",w,h);
        bounds.print();
        if(wearPath)printf(",\"wear_format\":\"fracture_erosion_order_v1\"");
        if(surface)printf(",\"surface_format\":\"normal_xy_finish_v1\"");
        printf(",\"touches_edge\":%s,\"render_ms\":%.3f,\"png_ms\":%.3f",edge?"true":"false",
               std::chrono::duration<double,std::milli>(done-start).count(),
               std::chrono::duration<double,std::milli>(end-done).count());
        if(anim){
            printf(",\"frame_width\":%d,\"frame_height\":%d,\"columns\":%d,\"frames\":%d,\"fps\":%d,"
                   "\"loop\":%s,\"impact_frame\":%d,\"foot_anchor_px\":",
                   width,height,cols,count,clip.fps,clip.loop?"true":"false",clip.impact);
            auto rest=model.rig;
            xy(project({(rest.farPaw.x+rest.nearPaw.x)*.5f,wolf?rest.farPaw.y+24:rest.nearPaw.y+27}));
            printf(",\"poses\":[");
            for(size_t i=0;i<frames.size();++i){
                const auto& f=frames[i];
                printf("%s{\"index\":%d,\"content_xywh\":",i?",":"",f.index);
                f.box.print();
                printf(",\"sockets\":{\"jaw\":");xy(f.jaw);
                printf(",\"head\":");xy(f.head);printf(",\"paw\":");xy(f.paw);
                if(dragon){printf(",\"wrist\":");xy(f.wrist);printf(",\"tail\":");xy(f.tail);}
                if(!dragon&&!wolf){printf(",\"chest\":");xy(f.chest);printf(",\"hip\":");xy(f.hip);}
                printf("}}");
            }
            printf("]");
        }
        puts("}");
        return 0;
    }catch(const std::exception& e){
        fprintf(stderr,"ff creature: %s\n",e.what());return 1;
    }
}
