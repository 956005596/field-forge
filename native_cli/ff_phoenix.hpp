// Dawn phoenix. The two feather fans flex about their wrists; only secondary
// vanes are perforated during wear. Keep the sweep order pose independent.
#pragma once
struct Phoenix: Creature {
    P beak{};
    float direction=1;
    P jawTip()const{return beak;}
    RGB ink=0x230f2c;
    void plume(Curve c,float radius,float tone,bool crest=false){
        // Narrow shaft divides an arched vane and a split trailing vane.
        auto rail=[&](float t,float u){
            float r=4*t*(1-t)*(1.24f-.55f*t);
            if(u>0)r*=.92f-.24f*sat(1-std::abs(t-.69f)*24)-.31f*sat(1-std::abs(t-.84f)*36);
            return c.at(t)+c.normal(t)*(r*radius*u*direction);
        };
        auto vane=[&](Paint m,float a,float b){
            film.sweep(m,26,[&](float t){return std::pair{world(rail(t,a)),world(rail(t,b))};});
        };
        vane(Paint{f(tone-.35f),f(tone-.08f),f(tone+.14f),.62f,radius*1.5f}.surface(Skin,.12f,.82f),.03f,1);
        vane(Paint{f(tone-.22f),f(tone+.1f),f(tone+.19f),.42f,radius*1.8f}.surface(Skin,-.87f,.12f),-1,.04f);
        vane(Paint{f(tone-.08f),f(tone+.21f),f(1)}.surface(Polished,-.96f,-.71f),-1,-.84f);
        pen(f(tone-.31f),radius*.085f,c.a,c.b,c.c,c.d);
        pen(f(tone+.16f),radius*.05f,rail(.04f,-.06f),c.b,c.c,rail(.93f,-.08f));
        if(crest){
            for(int j=0;j<int(4*density);j++){
                float t=.27f+.12f*j+.025f*rnd();
                pen(f(tone-.2f),radius*.054f,rail(t,.02f),rail(t+.03f,.49f),rail(t+.07f,.8f),rail(t+.15f,1));
            }
        }
    }
    void tuft(P root,P tip,float r,float tone,float bend=0){
        P side=(tip-root).normal()*bend;
        plume({root,mix(root,tip,.25f)+side,mix(root,tip,.74f)+side,tip},r,tone);
    }
    void jewel(P center,float k){
        float r=12*k;
        oval(ink,center,r*1.15f,r*1.52f);
        oval(Paint{f(.98f),f(.58f),f(.96f)}.surface(Polished),center,r,r*1.37f);
        oval(Paint{RGB(0x0b2038),RGB(0x05808e),coat.aura}.surface(Polished),center,r*.71f,r*1.08f);
        oval(Paint(coat.aura).surface(Ember),center+P{-.18f*r,.3f*r},.23f*r,.49f*r);
        oval(Paint(f(1)).surface(Ember),center-P{.22f*r,.42f*r},.17f*r,.23f*r);
    }
    void streamer(P base,P control,P tip,float r,float tone,float curl,bool eye){
        P flow=delta[motion::Tail];
        P end=tip+flow*length;
        Curve c{base,control+flow*.29f,end+P{-curl,92},end};
        plume(c,r,tone,true);
        pen(f(.9f),r*.088f,c.a,c.b,c.c,c.d);
        if(eye){
            P a=c.at(.48f),b=c.at(.68f),d=c.at(.885f);
            P v=c.normal(.73f);
            shape({f(.51f),f(.93f),f(.64f)},a,b+v*r*.7f,c.at(.77f)+v*r*.57f,d,b-v*r*.6f,c.at(.77f)-v*r*.57f);
            shape({f(.21f),f(.025f),f(.39f)},c.at(.55f),b+v*r*.48f,c.at(.76f)+v*r*.34f,c.at(.85f),b-v*r*.48f,c.at(.76f)-v*r*.34f);
            pen(Paint(coat.aura).surface(Ember),r*.28f,b,c.at(.7f),c.at(.76f),c.at(.81f));
        }
    }
    void train(){
        P b=rig.hip;
        streamer(b,b+P{12,159},{37,341},20,.22f,-91,true);
        streamer(b,b+P{-14,172},{102,406},15,.47f,-72,false);
        streamer(b,b+P{36,185},{208,444},13,.26f,-56,false);
        streamer(b,b+P{104,211},{576,309},21,.43f,79,true);
        streamer(b,b+P{154,148},{602,259},9,.62f,32,false);
        streamer(b,b+P{-92,150},{400,413},20,.32f,79,false);
        streamer(b,b+P{-76,152},{501,395},30,.25f,62,true);
        streamer(b,b+P{17,148},{572,333},14,.58f,83,false);
        streamer(b,b+P{-12,99},{504,317},18,.32f,57,false);
    }
    void wing(float sign){
        direction=sign;
        bool near=sign>0;
        float k=near?1.f:.97f;
        float fan=val(motion::Fan);
        P shift=delta[motion::Wing];
        auto rel=[=](float x,float y){return P{x*sign*k,y*k};};
        P root=rig.shoulder+rel(18,-2);
        if(!near)root.y+=14;
        P elbow=root+rel(58+shift.x*.38f,-37+shift.y*.26f);
        P hand=root+rel(113+shift.x*.7f,-94+shift.y*.7f);
        auto tip=[&](float x,float y){
            // Outer flights lag the wrist and sweep through the lower arc on a strike.
            float spread=1+fan;
            return root+rel((x-20)*spread,y-228+shift.y*((shift.y<0?.61f:1.48f)-.0019f*y)-fan*54);
        };
        Curve shoulder{root,root+rel(72,9),elbow+rel(-4,-27),hand};
        if(film.wear)film.wear->web=true;
        for(int i=10;i>=0;--i){
            float t=i*.1f;
            P d=tip(245+210*t-264*t*t,20+257*t+7*sinf(t*5));
            P a=mix(hand,root,.15f+.73f*t);
            P b=hand+rel(71-57*t,18+118*t+shift.y*.3f);
            P c=d+rel(-28+17*t,110-95*t);
            plume({a,b,c,d},26*k,.26f+.13f*t,true);
        }
        if(film.wear)film.wear->web=false;
        for(int i=8;i>=0;--i){
            float t=i*.125f;
            P d=tip(208+245*t-279*t*t,24+224*t);
            P a=mix(hand,root,.24f+.62f*t);
            P b=hand+rel(19+22*t,18+70*t+shift.y*.2f);
            P c=d+rel(-32+9*t,72-75*t);
            plume({a,b,c,d},24*k,.55f+.10f*t-(near?0.f:.15f),true);
        }
        for(int i=8;i>=0;--i){
            float t=i*.125f;
            P d=tip(164+217*t-257*t*t,42+221*t);
            P a=mix(hand,root,.27f+.69f*t);
            P b=mix(hand,elbow,t)+rel(-4,41*t);
            plume({a,b,d+rel(-17,52-84*t),d},21*k,.84f-.15f*t-(near?0.f:.18f),true);
        }
        stroke({f(.19f),f(.47f),f(.76f),.9f},shoulder,26,34,28,3);
        for(int i=7;i>=0;i--){
            float t=i*.125f;
            P p=shoulder.at(.08f+t*.83f);
            tuft(p+rel(-18,-3),p+rel(47,62-48*t),20,.39f+.25f*t,sign*13);
            tuft(p+rel(-27,-1),p+rel(34,35-37*t),15,.86f-.17f*t,sign*8);
        }
        plume({elbow,elbow+rel(32,-96),hand+rel(8,-27),hand+rel(48,-93+shift.y*.25f)},14,.75f);
        plume({root,elbow+rel(0,-19),hand+rel(-52,-82),hand+rel(5,-58)},15,.5f);
        jewel(elbow+rel(23,-19),.9f*k);
    }
    void claw(P start,P wrist,float k){
        stroke({f(.16f),f(.41f),f(.67f),.9f},{start,start+P{12,32},wrist+P{11,-17},wrist},18*k,14*k,5*k,9*k);
        tuft(start+P{4,-14},wrist+P{17,-8},19*k,.58f,5);
        tuft(start+P{-9,-6},wrist+P{3,-5},15*k,.79f,2);
        oval(f(.56f),wrist,11*k,7*k);
        for(int j=1;j>=-1;j--){
            P p=wrist+P{j*7.f,0}*k;
            P q=p+P{-19.f+j*7.f,10.f-j*2.f}*k;
            P tip=q+P{-8.f+j*2.f,22.f+val(motion::Claw)*17}*k;
            stroke({f(.35f),f(.89f),f(.48f)}, {p,p+P{-14,-5},q+P{-6,-8},q},4*k,5*k,6*k,5*k);
            stroke(Paint{f(.09f),f(.44f),f(1)}.surface(Polished),{q,q+P{-9,4},tip+P{-6,-6},tip},5*k,6*k,3*k,0);
        }
    }
    void body(){
        P b=rig.hip,s=rig.shoulder;
        Curve spine{b,b+P{-14,-44},s+P{14,-18},rig.head};
        stroke({f(.25f),f(.56f),f(.98f),1.f},spine,37,77,62,32);
        for(float side:{1.f,-1.f}){
            for(int j=5;j>=0;j--){
                float t=.16f*j;
                P p=spine.at(t);
                tuft(p+P{18*side,-40},p+P{59*side,48},26,.46f+.19f*t,side*9);
                tuft(p+P{5*side,-21},p+P{43*side,48},22,.72f+.1f*t,-side*9);
            }
        }
        tuft(s+P{-12,-26},b+P{1,53},39,.37f,-3);
        tuft(s+P{-8,-5},b+P{-7,19},27,.64f,-3);
        jewel(s+P{-4,30},1.35f);
        for(float side:{-1.f,1.f}){
            P p=s+P{1,48};
            pen(f(.08f),6,p,p+P{29*side,-16},p+P{33*side,-44},s+P{67*side,-27});
            pen(f(.88f),3,p,p+P{29*side,-16},p+P{33*side,-44},s+P{67*side,-27});
        }
    }
    // The lower bill pivots at the corner of the gape. Keep the curved tip of
    // the maxilla in front of the lower one, even during the diving cry.
    void bill(float gape){
        auto hinged=[&](float x,float y){
            float a=-.68f*gape,c=cosf(a),s=sinf(a);
            return P{-8+(x+8)*c-(y-15)*s,15+(x+8)*s+(y-15)*c};
        };
        P tip=hinged(-79,29),hinge{-5,14};
        beak=world(tip);
        RGB horn=0x180e25,slate=0x44334b,brim=0xf79931;
        shape({horn,RGB(0x601126),ink},hinge,{-37,4},{-83,7},{-86,21},
              hinged(-8,38),tip+P{-14,4});
        shape({RGB(0x6d1727),RGB(0xf34b42),RGB(0x75152c)},hinge,
              hinged(-22,14),hinged(-50,15),tip,hinged(-31,31),hinged(-60,31));
        pen(f(.76f),2,hinged(-22,19),hinged(-33,15),hinged(-51,18),hinged(-68,24));
        shape(horn,tip,hinged(-43,16),hinged(-22,15),hinge,hinged(-55,53),hinged(-19,38));
        shape({slate,RGB(0xa84a24),brim,.7f},tip,hinged(-48,24),hinged(-29,23),hinge,
              hinged(-53,44),hinged(-25,39));
        pen(f(.83f),3,tip,hinged(-56,30),hinged(-27,23),hinge);
        // Horn, cutting edge, and the curved saddle of the cere.
        P hook{-99,55},root{-43,-12};
        shape(horn,hook,{-122,7},{-86,-12},root,{-83,13},{-44,34});
        shape(Paint{horn,RGB(0x392e45),RGB(0x95614d),.7f}.surface(Polished),hook,{-117,11},{-85,-11},root,
              {-95,20},{-61,19});
        shape({RGB(0x48324a),RGB(0xc5a599),RGB(0x7f5048)}, {-101,41},{-108,16},{-86,-3},{-69,-3},
              {-100,24},{-89,8});
        pen(f(.99f),2.3f,{-102,36},{-103,11},{-76,-10},root);
        shape({f(.38f),brim,f(.6f),.93f}, {-83,2},{-65,-20},{-49,-23},{-28,7},
              {-74,9},{-74,22});
        shape({brim,f(.75f),f(.44f)}, {-84,3},{-70,-15},{-49,-16},{-32,1},
              {-72,1},{-57,-6});
        shape({RGB(0x904324),brim,f(.78f)}, {-86,23},{-69,14},{-41,18},hinge,{-67,28},{-33,25});
        pen(horn,2.2f,{-92,30},{-69,12},{-45,30},hinge);
        pen(f(.97f),1.95f,{-84,23},{-62,13},{-40,19},hinge);
        oval(f(.78f),{-63,3},10,5,-2.4f);
        oval({RGB(0x291322),RGB(0x4e1d1f),RGB(0xa84b20)},{-63,2},8.4f,3.4f,-2.1f);
        pen(f(.98f),1.7f,{-73,3},{-68,-4},{-60,-4},{-52,-2});
    }
    void gaze(){
        const float eye=1-.985f*val(motion::Blink);
        // Socket curves up into the dark stripe behind a round raptor iris.
        shape({f(.25f),ink,f(.33f),1}, {-53,-1},{-31,-46},{-8,-16},{58,-39},
              {-32,40},{8,12});
        shape({f(.56f),f(.85f),f(.36f)}, {-46,3},{-17,31},{21,4},{51,-29},
              {-23,36},{22,6});
        oval(ink,{-21,-4},23,20,-4);
        oval({RGB(0x4f2629),RGB(0xfc9836),RGB(0xffdc87)}, {-22,-5},19,18*eye);
        oval(RGB(0x150f29),{-22,-5},17,16.7f*eye);
        oval(Paint{RGB(0x02344b),RGB(0x108aa2),coat.aura,.38f}.surface(Ember),
             {-23,-5},15.5f,15.5f*eye);
        for(int j=0;j<13;j++){
            float a=.34f+j*.21f;
            P v{cosf(a),sinf(a)*eye},c{-23,-5};
            pen(j%2?coat.aura:RGB(0x21718b),1.1f*eye,c+v*8,c+v*10,c+v*13,c+v*15);
        }
        oval(RGB(0x080c20), {-25,-5},9.6f,11.2f*eye);
        oval(Paint(f(1)).surface(Ember),{-30,-5+1*eye},3.25f,3.35f*eye);
        oval(Paint(coat.aura).surface(Ember),{-18,-5+6*eye},1.95f,1.95f*eye);
        pen(ink,3.7f,{-47,-1},{-27,-17+12*(1-eye)},{-4,-6+6*(1-eye)},{24,-26});
        for(int k=0;k<5;k++){
            float y=k*3.f;
            pen(f(.16f+.042f*k),3.8f,{1,-8+y},{18,-22+y},{29,-12+y},{63-3.f*k,-38+3.2f*k});
        }
        // The brow flows directly into the crest, higher than the eye itself.
        shape({f(.47f),f(.81f),f(.53f),.75f},{-61,-5},{-44,-50},{-6,-33},{39,-50},
              {-26,-17},{-6,-8});
        pen(f(1),4,{-60,-5},{-38,-19},{-17,-10},{28,-36});
        for(int i=0;i<5;i++){
            float x=i*7.f;
            pen(f(.95f),1.6f,{-55+x,-15-x*.22f},{-44+x,-23},{-35+x,-23},{-22+x,-35});
        }
    }
    void face(){
        auto crown=[&](float x,float y){return P{x*rig.spread,y*rig.height};};
        // Swept flame streamers and a deep russet nape silhouette.
        plume({{-18,-29},crown(-3,-83),crown(71,-65),crown(65,-139)},14,.45f,true);
        plume({{-25,-22},crown(29,-96),crown(115,-57),crown(143,-139)},17,.34f,true);
        plume({{-33,-27},crown(15,-80),crown(109,-65),crown(113,-122)},12,.77f,true);
        for(int i=0;i<5;i++)
            tuft({7,-16},crown(148-i*13.f,-84+34*i),27,.12f+.036f*i,22);
        for(int i=0;i<4;i++)
            tuft({-19,1},{43+i*17.f,88-i*15.f},25,.29f+i*.065f,19);
        oval({f(.66f),f(.87f),f(.38f),.9f},{3,-3},62,59,-12);
        // Long cheek feathers layer over the warm shadows at the throat.
        for(int i=4;i>=0;i--){
            float x=38+18*i,y=80-20*i;
            lock({{-12,5},{-18+8.f*i,42},{x*.43f,56-13.f*i},{x,y}},19,.73f+.046f*i,.96f);
            lock({{-14,5},{-12+9.f*i,32},{x*.48f,45-i*14.f},{x-2,y-14}},13,.94f,.84f);
        }
        for(int i=0;i<4;i++){
            float y=-77+19.f*i;
            lock({{-37,-19},{-16,-69+i*10.f},{72,-43+12.f*i},{119-6.f*i,y}},18,.61f+.08f*i,.87f);
        }
        lock({{-47,-22},{-20,-65},{12,-46},{63,-88}},13,.8f,.93f);
        lock({{-55,-8},{-42,-53},{-4,-51},{28,-69}},14,.91f,.74f);
        lock({{-24,21},{-25,55},{9,57},{39,76}},15,.66f,.91f);
        lock({{-22,21},{-20,40},{6,56},{28,56}},13,.82f,.93f);
        // Short feathers under the ear soften the boundary with the neck.
        for(int i=0;i<5;i++){
            float y=i*6.f;
            lock({{2,-15+y},{34,-12+y},{44,-14+y*1.2f},{78,-29+y*1.8f}},11,.94f-i*.03f,1);
        }
        bill(val(motion::Jaw));
        gaze();
    }
    void draw(){
        train();wing(-1);wing(1);
        claw(rig.hip+P{-24,-8},rig.farPaw,.8f);
        claw(rig.hip+P{14,-8},rig.nearPaw,1.05f);
        body();
        origin=pivot=rig.head;
        zoom={rig.scale,rig.scale};
        float angle=val(motion::Roll)*.01745329252f;
        axis={cosf(angle),sinf(angle)};
        face();
    }
};
