#pragma once
// Briar sprout. Forked twigs bend at the branch, root feet stay planted.
struct Sprout: Creature {
    const RGB night=0x200f23,seedling=0xbafa8a,moss=0x247451;
    P jawTip()const{return world({0,68+21*val(motion::Jaw)});}
    void foliage(P base,P tip,float w,float l){
        P v=(tip-base).normal()*w;
        P a=mix(base,tip,.32f),b=mix(base,tip,.66f);
        RGB green=mix(moss,RGB(0x99d840),l);
        shape({moss,green,seedling,.86f,9},base,a-v*2,b-v*.5f,tip,a+v*.86f,b+v*1.43f);
        shape({green,seedling,RGB(0xffe895)},base,a-v*1.94f,b-v*.45f,tip,a,b);
        pen(RGB(0xfff2ac),2.9f,base,a,b,tip);
        for(float t:{.26f,.48f,.71f}){
            P c=mix(base,tip,t);
            pen(moss,1.8f,c,c+v*.5f,c+v*.8f,mix(c,tip,.46f)+v*.48f);
        }
    }
    void bough(Curve c,float r){
        stroke(night,c,r+2,r+3,r*.75f+3,3);
        stroke({f(.09f),f(.55f),f(.84f),.9f,24},c,r,r,r*.75f,1);
        for(float u:{-.6f,.1f,.61f}){
            P n=c.normal(.4f)*(r*u);
            pen(u<0?f(.73f):f(.24f),r*.15f,c.a+n,c.b+n,c.c+n*.76f,c.d);
        }
    }
    void limb(float s){
        zoom={s,1};origin=rig.shoulder;
        P foot{84,124};
        bough({{41,37},{91,41},{65,134},foot+P{61,20}},36);
        for(int i=0;i<3;i++){
            float x=i*27.f;
            bough({{64+x*.55f,105},{40+x,111},{47+x,151},{25+x*1.72f,151}},17);
        }
        P wrist=P{196,41}+delta[motion::Near],elbow=mix(P{166,81},wrist,.35f);
        bough({{65,1},{121,52},elbow,wrist},30);
        oval({f(.77f),f(.42f),f(.17f),1,16},wrist,34,37);
        for(int i=0;i<3;i++){
            float y=15*i;
            bough({wrist+P{7,y-16},wrist+P{46,y-28},wrist+P{59,y-87},wrist+P{38+y,y-82}},11);
        }
        foliage(wrist+P{-7,-15},wrist+P{6,-94},20,.52f);
        foliage(wrist+P{-12,-10},wrist+P{46,-67},18,.25f);
    }
    void face(float s){
        zoom.x=s*rig.scale;
        P breeze=delta[motion::Tail];breeze.x*=s;
        P fork{152,-101},tip=P{209,-133}+breeze*.45f;
        bough({{83,-3},{179,-60},{127,-92},tip},26);
        bough({fork,{155,-121},{137,-139},{151,-166}},13);
        foliage(fork,tip+P{26,-32},23,.43f);
        foliage(fork,tip+P{33,52},24,.18f);
        foliage(fork,tip+P{53,9},24,.8f);
        for(int j=0;j<3;j++){
            float y=j*27;
            foliage({95,14+y*.45f},{174-y*.44f,21+y},18,.2f+j*.22f);
        }
    }
    void draw(){
        for(float side:{-1.f,1.f})limb(side);
        zoom={1,1};
        oval({f(.45f),f(.23f),f(.11f),1,35},{0,50},104,73);
        oval({f(.11f),f(.46f),f(.33f),.91f,26},{0,65},59,45);
        for(float s:{-1.f,1.f}){
            zoom.x=s;
            for(int j=0;j<4;j++)foliage({11,16},{36+33.f*j,115-24.f*j},26,.32f+j*.13f);
        }
        zoom={rig.scale,rig.scale};origin=pivot=rig.head;
        float tilt=val(motion::Roll)*.017453293f;
        axis={cosf(tilt),sinf(tilt)};
        for(float s:{-1.f,1.f})face(s);
        zoom.x=rig.scale;
        // A hollow stump with a band of pale heartwood around the cut.
        oval(night,{0,-4},145,129);
        oval({f(.8f),f(.58f),f(.25f),.96f,45},{0,-6},142,125);
        for(int j=-4;j<=4;j++){
            float x=30.f*j;
            Curve c{{x,-92},{x+12,-24},{x*1.04f-11,54},{x*.67f,122-x*x*.0022f}};
            stroke({f(.56f),f(.64f-.002f*fabsf(x)),f(.24f),.85f,13},c,18,18,19,4);
            pen(f(.2f),3,c.a,c.b+P{18,4},c.c+P{11,12},c.d);
            pen(f(.76f),2,c.a,c.b+P{14,4},c.c+P{7,12},c.d);
        }
        oval(night,{0,-94},138,45);
        oval({f(.75f),f(.92f),f(.54f)}, {0,-96},135,39);
        for(float w:{109.f,87.f,67.f,38.f}){
            oval(f(.41f),{-4,-96},w,w*.26f,2);
            oval(f(.67f),{-4,-96},w-6,w*.26f-3,2);
        }
        P tip=delta[motion::Tail];
        bough({{0,-95},{-14,-129},{4,-153},P{-4,-159}+tip*.4f},10);
        foliage({-5,-144},P{-104,-191}+tip,29,.29f);
        foliage({-5,-138},P{91,-204}+tip,31,.88f);
        for(float s:{-1.f,1.f}){
            zoom.x=s*rig.scale;
            const float lid=1-.98f*val(motion::Blink);
            P c{62,7};
            oval({f(.14f),f(.35f),f(.78f)},c,47,48,-9);
            oval(night,c,40,42,-8);
            oval({f(0),f(.03f),moss},c,34,36*lid,-7);
            oval(Paint(coat.aura).surface(Ember),c-P{4,2},19,25*lid,-4*lid);
            oval(RGB(0x09373f),c-P{6,3},8,18*lid);
            oval(RGB(0xfaffdf),c-P{11*s,10*lid},5*lid,6*lid);
            bough({{11,-9},{33,-47},{90,-54},{130,-42}},14);
            for(int j=0;j<3;j++){
                float x=85.f+j*11;
                pen(f(.85f),3,{x,42},{x,52},{x-9,58},{x-9,64});
            }
        }
        zoom.x=rig.scale;
        float jaw=val(motion::Jaw);
        shape(night,{-38,49},{-17,53},{19,52},{38,43},{-22,80+30*jaw},{18,79+30*jaw});
        shape(f(.98f),{-27,50},{-22,51},{-20,51},{-15,51},{-22,65},{-16,65});
        shape(f(.98f),{15,50},{20,49},{23,48},{28,47},{22,65},{22,65});
        pen(f(.83f),3,{-33,65},{-18,83+29*jaw},{19,81+28*jaw},{40,49});
    }
};
