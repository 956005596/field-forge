#pragma once
// A three-quarter view, with a low gait and a single forward-sweeping horn.
struct Beetle: Creature {
    const RGB dusk=0x271d32, steel=0x675573, shine=0xbab1ce;
    P jawTip()const{return world({-21,84});}
    void leg(P base,P knee,P foot,float side,float k){
        P ankle=foot-P{side*19,13};
        Curve thigh{base,base+P{21*side,11},knee+P{-20*side,3},knee};
        Curve shin{knee,knee+P{24*side,7},ankle+P{-14*side,-25},ankle};
        stroke(f(0),thigh,18*k,29*k,21*k,13*k);
        stroke({f(.29f),steel,f(.09f),1},thigh,14*k,23*k,19*k,11*k);
        oval(f(0),knee,18*k,18*k);
        stroke(f(0),shin,15*k,21*k,17*k,6*k);
        stroke(Paint{steel,dusk,f(.08f),1}.surface(Polished),shin,12*k,18*k,13*k,4*k);
        for(int i=0;i<3;i++){
            auto p=shin.at(.26f+i*.2f);
            stroke({dusk,steel,f(.04f)},{p,p+P{10*side,4},p+P{18*side,-2},p+P{24*side,-8}},8*k,9*k,4*k,0);
        }
        pen(f(.85f),2*k,knee+P{0,-11},shin.b+P{1,-14},shin.c+P{12,-9},ankle);
        oval({shine,steel,dusk,1},knee,13*k,12*k,-3*side);
        stroke({dusk,steel,f(0),1},{ankle,ankle+P{4*side,12},foot,foot+P{15*side,1}},7*k,16*k,10*k,0);
        pen(f(.55f),4*k,ankle,foot-P{3*side,6},foot,foot+P{16*side,1});
    }
    void back(){
        origin=rig.hip;
        oval(f(0),{0,6},169,139);
        oval({f(.37f),f(.24f),f(.02f),1},{0,6},163,133);
        for(int i=0;i<3;i++){
            auto p=P{27.f+i*29,83};
            pen(f(.57f),4,p,p+P{-1,15},p+P{6,38},p+P{19,42});
        }
        oval(Paint{f(.89f),f(.58f),f(.21f),1,18}.surface(Polished),{0,-20},165,122,20);
        const P a{-87,-108},b{163,55};
        shape(f(.05f),a,{-36,-183},{196,-86},b,{-186,24},{-30,167});
        shape(Paint{f(.81f),f(.68f),f(.34f),1,28}.surface(Polished),a,{-32,-175},{194,-79},b,{-176,24},{-30,153});
        pen(f(.94f),4,a,{-32,-175},{194,-79},b);
        for(int i=0;i<5;i++){
            const float y=31*i;
            pen(f(.51f),1.7f,a,{-46-y*.63f,-166+y*1.1f},{173-y,-57+y*1.2f},b);
        }
        pen({f(.43f),f(.9f),f(.65f)},5,a,{-168,16},{-19,145},b);
        pen(f(.94f),12,{-29,-114},{35,-125},{114,-71},{129,-33});
        pen(f(1),5,{-4,-113},{11,-117},{28,-109},{45,-100});
        oval(f(.96f),{73,-78},9,4,5);
        origin=rig.shoulder;
        oval(f(.02f),{0,-5},138,124,-20);
        oval(Paint{steel,dusk,f(.04f),1,17}.surface(Polished),{0,-7},132,115,-21);
        pen(f(.8f),6,{-35,-115},{47,-155},{153,-88},{122,33});
        pen(shine,8,{-111,-47},{-81,-97},{-20,-129},{49,-105});
        for(int i=0;i<14;i++){
            P root{85.f+i*3,32.f-i*3};
            lock({root,root+P{22,11},root+P{11,22},root+P{16,31+rnd()*9}},4,.33f+rnd()*.21f);
        }
        origin={};
    }
    void antenna(float side){
        const float twitch=val(motion::Claw);
        P start{78*side,-3},top{143*side,-81+twitch*66*side};
        Curve stem{start,start+P{26*side,-36},top+P{-33*side,-14},top};
        stroke(f(0),stem,8,5,4,4);
        pen(shine,2,start,stem.b,stem.c,top);
        for(int i=0;i<3;i++){
            auto a=stem.at(.81f+i*.085f);
            stroke({f(.12f),f(.73f),f(.97f),1},{a,a+P{12*side,-1},a+P{7*side,-17},a+P{(4+i*8)*side,-33.f+i*6}},3,9,8,0);
        }
    }
    void eye(P p,float r){
        const float slit=1-.93f*val(motion::Blink);
        oval(f(.02f),p,r*1.12f,r*1.21f);
        oval(Paint{f(.45f),coat.aura,f(1)}.surface(Ember),p,r,r*1.1f*slit);
        oval(Paint{steel,f(0),f(.14f)}.surface(Polished),p+P{-r*.13f,-2*slit},r*.72f,r*.88f*slit);
        oval(f(1),p+P{-r*.33f,-r*.43f*slit},r*.25f,r*.19f*slit);
        oval(shine,p+P{r*.33f,r*.32f*slit},r*.09f,r*.1f*slit);
    }
    void head(){
        origin=pivot=rig.head;
        float a=val(motion::Roll)*.017453293f;
        axis={cosf(a),sinf(a)};
        zoom={rig.scale,rig.scale};
        antenna(-1);
        oval(f(0),{0,0},123,91,-9);
        oval(Paint{steel,dusk,f(.04f),1,32}.surface(Polished),{0,-1},118,86,-9);
        pen(f(.93f),4,{-108,-26},{-68,-104},{28,-99},{78,-68});
        for(float side:{-1.f,1.f}){
            P base{-27+side*29,51},tip{-27+side*4,84};
            stroke({f(.14f),steel,f(.22f),1},{base,base+P{9*side,16},tip+P{17*side,1},tip},18,19,10,0);
            pen(f(.87f),3,base,base+P{22*side,25},tip+P{15*side,4},tip);
        }
        antenna(1);
        eye({-85,7},22);
        eye({36,4},30);
        for(float side:{-1.f,1.f}){
            for(int j=0;j<12;j++){
                P a{-26+side*(57.f+j*2),38+j*.65f};
                P b=a+P{side*(6+13*rnd()),11+14*rnd()};
                lock({a,a+P{side*9,5},b+P{-side*6,-5},b},4,.34f+.23f*rnd());
            }
            oval(f(.05f),{-26+side*10,29},4,3,-side);
            pen(f(.42f),1.7f,{-26+side*16,28},{-26+side*14,21},{-26+side*9,22},{-26+side*6,29});
        }
        oval({steel,dusk,f(.07f),1},{-30,-20},39,26,-3);
        const P tip{-93*rig.spread,-236*rig.height};
        Curve horn{{-30,-27},{-58,-78},{-150,-88},tip};
        stroke(f(0),horn,41,41,21,0);
        stroke(Paint{dusk,steel,f(.78f),1}.surface(Polished),horn,37,35,18,0);
        pen(shine,9,{-56,-23},{-97,-70},{-158,-102},tip);
        pen(f(1),3,{-64,-33},{-105,-81},{-157,-109},tip);
        pen(f(.09f),11,{-10,-23},{-44,-77},{-144,-104},tip);
        pen(f(.89f),4,{1,-29},{-21,-75},{-136,-107},tip);
    }
    void draw(){
        leg(rig.hip,{493,341},{495,399},1,.75f);
        leg(rig.shoulder,{252,339},{192,418},-1,.79f);
        leg(rig.shoulder,{129,337},rig.farPaw,-1,.91f);
        back();
        leg(rig.hip+P{13,78},rig.hock+P{77,-18},rig.rearPaw,1,.97f);
        leg(rig.shoulder+P{12,62},rig.hock+P{-33,11},{433,438},1,1);
        leg(rig.shoulder,rig.shoulder+P{25,112},rig.nearPaw,-1,1.14f);
        head();
    }
};
