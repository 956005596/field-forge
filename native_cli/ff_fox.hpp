#pragma once
// Arctic kit. The brush is anchored at the hip and fanned at the white tip.
struct Fox: Creature {
    RGB ink=0x070d23,ice=0xedffff,rose=0xb06b88;
    P jawTip()const{return world({0,69+33*val(motion::Jaw)});}
    void tail(){
        origin=rig.hip;
        P sway=delta[motion::Tail];
        auto t=[&](float x,float y){
            float k=sat((-y+18)/263);
            return P{x,y}+sway*(k*k);
        };
        Curve core{{4,13},t(144,16),t(176,-129),t(80,-211)};
        stroke({f(.14f),f(.25f),f(.52f),1,72},core,34,72,114,0);
        for(int i=0;i<16;i++){
            float u=i/15.f,r=rnd();
            lock({t(25,24-u*55),t(114-u*94,48-u*99),t(195-u*123,-41-u*96),
                  t(147-u*116+15*r,-125-u*33-35*r)},32,.34f+u*.25f,.66f);
        }
        // The light band breaks up into interlocking locks where it meets the slate undercoat.
        for(int i=0;i<16;i++){
            float u=i/15.f,r=rnd();
            lock({t(164-u*109,-70-42*r),t(182-u*119,-128-19*r),
                  t(119-u*104,-222+u*70),t(61-u*51,-242+87*u+24*r)},
                 21,.79f+.19f*r,.98f);
        }
        for(int i=0;i<10;i++){
            float u=i/9.f;
            lock({t(91-u*41,-10),t(162-u*134,-14),t(144-u*108,-56),t(177-u*154,-69-42*rnd())},
                  16,.54f+.15f*rnd(),.53f);
        }
    }
    void paw(P root,P foot,float size,float light){
        origin={};zoom={1,1};
        P joint=mix(root,foot,.56f)+P{18,0};
        stroke({f(.24f),f(light),f(.15f),.9f,48},{root,joint,joint,foot},40*size,32*size,19*size,23*size);
        origin=foot;zoom={size,size};
        oval({f(light),f(.29f),ink,1},{-5,-10},38,23,-5);
        for(int i=0;i<3;i++){
            float x=i*20-30,y=(i-1)*(i-1)*-3.f;
            oval({f(light+.08f),f(.23f),f(.08f),1},{x,y},14,15,3);
            pen(f(.58f),3,{x+8,y-4},{x+5,y-14},{x-8,y-12},{x-13,y-1});
            shape({f(.42f),f(.9f),ice},{x-4,y+3},{x-11,y+7},{x-11,y+11},{x-12,y+15},{x+3,y+4},{x-5,y+13});
        }
    }
    void ear(float s){
        zoom.x=s*rig.scale;
        float flick=val(motion::Fan)*(1+.24f*s);
        P tip{117*rig.spread+flick*49,-193*rig.height+flick*111};
        shape({f(.12f),f(.25f),f(.07f),1,32},{73,-27},{-12,-73},tip+P{-36,18},tip,{151,-37},tip+P{19,40});
        shape({rose,RGB(0x683d60),f(.08f),1},{79,-46},{28,-71},tip+P{-54,48},tip+P{-5,24},{129,-59},tip+P{13,63});
        lock({{25,-73},{52,-134},tip+P{-37,36},tip+P{-1,1}},14,.68f,.26f);
        lock({{111,-59},{133,-100},tip+P{2,47},tip+P{0,4}},10,.41f,.15f);
        for(int i=0;i<8;i++){
            float x=64+i*6.f;
            lock({{69,-35},{x,-56},{x+9,-73},{x+13,-80-39*rnd()}},11,.77f,.95f);
        }
    }
    void cheek(float s){
        zoom.x=s*rig.scale;
        for(int i=0;i<9;i++){
            float y=-34+i*10.f;
            lock({{52,-25},{94,y-29},{105,y+9},{126+21*rnd(),y-25+28*rnd()}},26,.48f+.17f*rnd(),.24f);
        }
        for(int i=0;i<10;i++){
            float y=6+i*7.f;
            lock({{14,29},{54,y+7},{97,y+15},{141+13*rnd()-i*4,y-18*rnd()}},
                  19,.88f-.02f*i,.99f-.032f*i);
        }
        lock({{29,-46},{63,-86},{87,-22},{130,-44}},19,.69f,.39f);
        lock({{7,9},{22,-20},{43,-69},{84,-71}},18,.71f,.87f);
        lock({{17,10},{29,-10},{53,-31},{78,-44}},12,.83f,1);
    }
    void eye(float s){
        zoom.x=s*rig.scale;
        float o=1-val(motion::Blink);
        auto lid=[&](Paint c,float w){
            shape(c,{15,19},{25,15-w},{63,2-w},{84,-20},{31,17+w},{65,6+w});
        };
        lid(ink,34*o+2);
        lid(Paint{RGB(0xffbd38),coat.aura,RGB(0x9c2c1d)}.surface(Ember),27*o);
        oval(ink,{44,6},12,19*o+.1f,-1);
        oval(ice,{40,1},5.6f,5.6f*o+.1f);
        oval(ice,{52,12},2,2*o+.1f);
        pen(ink,4,{14,18},{38,9-27*o},{69,4-27*o},{92,-33});
        pen(ink,3,{16,17},{16,30},{31,39},{47,44});
        pen(f(.96f),2,{17,27},{38,26+29*o},{76,11+21*o},{83,-9});
    }
    void face(){
        origin=pivot=rig.head;
        float angle=(val(motion::Roll)-4)*.017453293f;
        axis={cosf(angle),sinf(angle)};
        zoom={rig.scale,rig.scale};
        for(float s:{-1.f,1.f})ear(s);
        zoom.x=rig.scale;
        oval({f(.74f),f(.48f),f(.16f),1,118},{0,-6},114,96);
        for(float s:{-1.f,1.f})cheek(s);
        zoom.x=rig.scale;
        for(int i=0;i<14;i++){
            float x=(i-7)*7.f;
            lock({{x*.4f,-32},{x,-64},{x+10,-104},{x+29,-126+fabsf(x)*.74f+22*rnd()}},
                 17,.57f+.17f*rnd(),.83f);
        }
        lock({{12,-91},{3,-59},{-23,-35},{-5,8}},20,.72f,.94f);
        for(float s:{-1.f,1.f})eye(s);
        zoom.x=rig.scale;
        float j=val(motion::Jaw);
        oval({f(.94f),f(.87f),f(.51f),1},{0,55+20*j},40,23+13*j);
        oval(ink,{0,52+13*j},37,15+17*j);
        oval({RGB(0x963956),RGB(0xe97c87),RGB(0xc85164),1},{0,61+21*j},18,4+6*j);
        pen(RGB(0xa53d52),1.9f,{0,57+16*j},{1,57+19*j},{0,61+20*j},{0,62+22*j});
        for(float s:{-1.f,1.f}){
            zoom.x=rig.scale*s;
            shape(ice,{23,53},{21,65},{24,69},{25,74},{39,57},{28,69});
            oval({f(.72f),ice,f(.93f),.72f,22},{19,43},35,18,0);
            for(int i=0;i<3;i++){
                float y=38+i*7;
                pen(ice,1.5f,{33,y},{55,y-2},{98,y+1},{138,y+12*i-17});
            }
        }
        zoom.x=rig.scale;
        shape({f(.42f),ink,ink,1},{0,49},{-16,42},{-29,26},{0,28},{16,42},{29,26});
        oval(f(.61f),{-5,33},6,2,-1);
    }
    void draw(){
        tail();
        paw(rig.shoulder+P{-51,0},rig.farPaw,.91f,.32f);
        origin={};zoom={1,1};
        P haunch=mix(rig.hip,rig.hock,.5f);
        stroke({f(.34f),f(.26f),f(.18f),1,65},
               {rig.hip,haunch,rig.hock,rig.hock+P{0,15}},58,60,45,33);
        oval({f(.27f),f(.34f),f(.18f),1},rig.hock,40,37);
        paw(rig.hock,rig.rearPaw,.95f,.47f);
        origin=rig.hock;zoom={1,1};
        for(int i=0;i<6;i++){
            float x=i*11-31;
            lock({{x-20,-42},{x-15,-12},{x+6,13},{x+5,23+12*rnd()}},17,.28f+.12f*rnd(),.37f);
        }
        origin={};zoom={1,1};
        stroke({f(.41f),f(.43f),f(.31f),1,117},{rig.shoulder,rig.shoulder+P{72,-18},rig.hip+P{-63,-4},rig.hip},84,104,74,69);
        oval({f(.68f),f(.43f),f(.13f),1,87},rig.hip,88,85);
        for(int i=0;i<9;i++){
            float y=i*12-61+12*rnd();
            P h=rig.hip;
            lock({h+P{-43,y},h+P{6,y-15},h+P{54,y},h+P{52+28*rnd(),y+7+31*rnd()}},23,.61f-.032f*i,.29f);
        }
        paw(rig.shoulder+P{43,-2},rig.nearPaw,1.08f,.56f);
        origin=rig.shoulder;
        zoom={1,1};
        oval({f(.43f),f(.63f),f(.2f),1,82},{-8,-1},106,80);
        for(float s:{-1.f,1.f}){
            zoom.x=s;
            for(int i=0;i<12;i++){
                float x=98-i*9.f;
                lock({{x*.7f,-50},{x+27,-23},{x+11,24},{x*.78f+9*rnd(),69-39*x/101+24*rnd()}},
                     21,.91f-.18f*rnd(),.51f);
            }
        }
        face();
    }
};
