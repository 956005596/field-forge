// Red-eared night bat. Membranes span the gaps between five articulated
// fingers. The ears flex behind the face when the wings reverse direction.
#pragma once
struct Bat: Creature {
    P bite{};
    P jawTip()const{return bite;}
    RGB shadow=0x160d23, wine=0x6d173d, rose=0xdb254f, peach=0xff9780;
    Paint ivory=Paint{0xd1a6ae,0xffecd3,0xfffdee,.47f}.surface(Polished);
    void wing(float side){
        origin=rig.shoulder;
        zoom={side,1};
        P beat=delta[motion::Wing];
        float fan=val(motion::Fan);
        P wrist={183+beat.x,-140+beat.y};
        auto tip=[&](float x,float y,float k){
            return P{x*(1+fan*k),y+beat.y*k*1.4f};
        };
        P elbow={117+beat.x*.42f,-48+beat.y*.52f};
        P p[5]={tip(289,-5,1.15f),tip(238,42,1),tip(178,71,.78f),
                tip(109,68,.45f),{36,36}};
        std::array<Curve,5> rays;
        for(int i=0;i<5;++i){
            P bow=i==4?P{-8,-9}:P{37.f-7*i,-12.f+4*i};
            rays[i]={wrist,mix(wrist,p[i],.29f)+bow,mix(wrist,p[i],.7f)+bow*.56f,p[i]};
        }
        // Stretch the scalloped trailing edge back towards each knuckle.
        if(film.wear)film.wear->web=true;
        for(int i=0;i<4;++i){
            auto span=[&](float t,float u){
                P v=mix(rays[i].at(t),rays[i+1].at(t),u);
                return v+(wrist-v)*(.29f*4*u*(1-u)*t*t*t);
            };
            RGB flare=i==0?peach:coat.aura;
            for(int j=0;j<24;++j){
                float a=j/24.f,b=(j+1)/24.f;
                float u=(a+b)-1;
                float light=1-.56f*u*u;
                Paint web{RGB(0x361233)*light,mix(wine,i==0?rose:RGB(0xc81e4a),light),flare*light};
                film.sweep(web.surface(Web,a*1.6f-.8f,b*1.6f-.8f),26,[&](float t){
                    return std::pair{world(span(t,a)),world(span(t,b))};
                });
            }
            film.sweep(Paint{wine,peach,rose}.surface(Web),25,[&](float t){
                return std::pair{world(span(1,t)),world(span(.973f,t))};
            });
        }
        if(film.wear)film.wear->web=false;
        for(int i=0;i<5;++i){
            Curve c=rays[i];
            stroke({shadow,0x36102e,shadow,.8f},c,12-i,8,4,.8f);
            pen({f(.52f),wine,rose},3.2f,c.a,c.b,c.c,c.d);
        }
        Curve arm{{24,3},elbow+P{10,4},elbow+P{-20,4},wrist};
        stroke({shadow,f(.31f),f(.18f),1},arm,26,31,13,11);
        pen({f(.28f),f(.56f),f(.75f)},6,{36,-10},elbow,elbow-P{32,18},wrist-P{3,7});
        oval({f(.52f),f(.24f),shadow},wrist,15,15);
        shape(ivory,wrist-P{6,0},wrist-P{16,18},wrist+P{2,-39},wrist+P{23,-37},
              wrist+P{21,-9},wrist+P{1,-20});
        pen({f(.63f),f(.5f),wine},4,wrist,rays[0].b,rays[0].c,p[0]);
    }
    void ear(){
        float tilt=delta[motion::Wing].y*.12f;
        P tip={117*rig.spread+tilt,-179*rig.height+tilt};
        P base={67,-18};
        shape({shadow,f(.39f),f(.58f),.75f},base,{-4,-80},{51,-138},tip,{141,-21},{116,-89});
        shape({wine,rose,peach,.85f},base,{26,-85},{65,-125},tip+P{-7,20},{129,-45},{101,-95});
        shape({shadow,wine,rose,.83f},{66,-37},{46,-75},{55,-83},tip+P{-15,41},{114,-53},{93,-102});
        pen({f(.32f),f(.72f),f(.95f)},4,{26,-60},{30,-124},{88,-154},tip);
        pen({wine,peach,0xffd0bc},3,{82,-46},{104,-54},{114,-91},tip+P{-6,22});
        for(int i=0;i<4;++i){
            float t=i*9.f;
            lock({{59,-42},{73,-66},{94-t,-76},{108-t,-95-t*.65f}},10,.49f+.037f*i,.75f);
        }
    }
    void eye(){
        float open=1-.97f*val(motion::Blink);
        P center={46,8};
        auto lens=[&](Paint m,float x,float y,float w,float h){
            oval(m,center+P{x,y*open},w,h*open,-.18f*w);
        };
        lens(shadow,0,0,34,34);
        lens(Paint{0x1e081d,0x320a25,0x742032}.surface(Polished),0,0,30,30);
        lens(Paint{wine,coat.aura,0xffec70,.45f}.surface(Ember),-3,1,24,27);
        lens(Paint{0x210621,0x22061c,0x541227}.surface(Polished),-6,-4,14,21);
        lens(Paint(0xfff2a5).surface(Ember),5,17,5,3);
        lens(Paint(0xffffff).surface(Ember),-12,-10,6,8);
        lens(Paint(peach).surface(Ember),-1,-16,3,3);
        stroke(shadow,{{10,7},{19,6-25*open},{59,-2-31*open},{86,-11-18*open}},.2f,11,7,0);
        lock({{5,-5},{26,-12-20*open},{57,-8-38*open},{79,-20-33*open}},10,.62f,.83f);
        pen({wine,rose,peach},3,{23,19},{34,18+25*open},{71,15+24*open},{78,4});
    }
    void face(){
        float turn=val(motion::Roll)*.017453293f;
        pivot=origin=rig.head;
        axis={cosf(turn),sinf(turn)};
        for(float side:{-1.f,1.f}){
            zoom={rig.scale*side,rig.scale};
            ear();
        }
        oval({f(.64f),f(.25f),f(.06f),1,48},{0,0},98,82);
        for(float side:{-1.f,1.f}){
            zoom.x=rig.scale*side;
            for(int j=0;j<9;++j){
                float a=j*9.f;
                lock({{51,-48+a},{82,-33+a},{88,6+a*.74f},{117-1.8f*j+10*rnd(),-14+a}},
                      15,.46f-.024f*j,.72f-.048f*j);
            }
            for(int j=0;j<7;++j){
                float a=j*8.f;
                lock({{11,25+a*.4f},{23+a*.36f,41},{43+a*.3f,60},{91-a,48+a*.72f}},
                      13,.52f-.04f*j,.63f-.05f*j);
            }
            lock({{22,-37},{47,-61},{78,-50},{94,-76}},16,.5f,.63f);
            lock({{8,-41},{25,-70},{61,-64},{69,-93}},20,.59f,.81f);
            eye();
        }
        lock({{-20,-48},{-21,-75},{-2,-77},{-27,-116}},19,.62f,.88f);
        lock({{-19,-42},{-6,-74},{31,-65},{41,-109}},25,.58f,.83f);
        lock({{-10,-28},{-27,-64},{19,-74},{9,-109}},22,.71f,.92f);
        lock({{6,-64},{7,-54},{-12,-46},{0,-16}},10,.62f,.48f);
        float gape=val(motion::Jaw);
        float bottom=55+gape*34;
        oval({f(.17f),f(.18f),f(.38f)}, {0,(31+bottom)*.5f},39+gape*4,(bottom-19)*.58f);
        oval(RGB(0x0b0616),{0,(31+bottom)*.5f},35+gape*4,(bottom-28)*.55f);
        oval({wine,0x92204a,rose},{0,bottom-6-5*gape},18+gape*4,6+5*gape);
        for(float side:{-1.f,1.f}){
            zoom.x=rig.scale*side;
            shape(ivory,{27,31},{30,38},{26,54},{18,65+5*gape},{9,32},{14,43});
            stroke(RGB(0x0b0616),{{0,29},{11,43},{32,33},{42,30}},4,4,3,0);
        }
        shape({peach,rose,wine,.9f},{0,15},{-31,12},{-10,31},{0,33},{31,12},{10,31});
        oval(RGB(0xffd8c7),{-4,18},5,2);
        bite=world({0,bottom});
    }
    void draw(){
        for(float side:{-1.f,1.f})wing(side);
        for(float side:{-1.f,1.f}){
            origin=side>0?rig.nearPaw:rig.farPaw;
            zoom={side,1};
            oval({f(.14f),f(.26f),f(.42f)}, {0,-4},21,22);
            for(int j=-1;j<=1;++j){
                P toe={j*11.f,5.f-4*j*j};
                stroke({f(.52f),f(.82f),f(.94f)},{toe,toe+P{4,10},toe+P{0,17},toe+P{-6,23}},6,7,4,0);
            }
        }
        origin=rig.hip;
        oval({f(.07f),f(.27f),f(.12f),.8f,32},{0,-13},68,60);
        for(float side:{-1.f,1.f}){
            zoom.x=side;
            for(int j=0;j<8;++j){
                float a=j*7.f;
                lock({{a,-28},{a,-4},{a+4,21},{a+13,51-.5f*a+9*rnd()}},15,.41f-.03f*j,.56f-.027f*j);
                lock({{0,-40},{20,-28+a*.52f},{36,-26+a*.76f},{86-a,-23+a*1.06f}},14,.52f-.035f*j,.69f-.04f*j);
            }
        }
        face();
    }
};
