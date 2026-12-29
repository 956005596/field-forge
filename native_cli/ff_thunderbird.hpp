// Storm roc. Mantled wings pivot above the shoulders while the forward
// talons sweep under the beak. Both sides use the same local rail order.
#pragma once
struct Thunderbird: Creature {
    P bill{};
    P jawTip()const{return bill;}
    const RGB ink=0x060c21,amber=0xcd701e,gold=0xffc34d,sun=0xffefac,copper=0x71301f;
    Paint light()const{return Paint(coat.aura).surface(Ember);}
    Paint gilded()const{return Paint{copper,gold,sun,.7f}.surface(Polished);}
    // Asymmetric vanes. The rachis divides a narrow pale leading edge from
    // the broad, notched trailing edge and tracks the feather's local bend.
    void flight(Curve c,float width,float tone,bool stripe=false){
        auto edge=[&](float t,float u){
            float w=width*4*t*(1-t)*(.99f+.23f*t);
            if(u>.0f)w*=1-.23f*sat(1-fabsf(t-.78f)*33)-.47f*sat(1-fabsf(t-.87f)*39);
            return c.at(t)+c.normal(t)*(w*u);
        };
        auto band=[&](Paint mat,float a,float b){
            film.sweep(mat,32,[&](float t){return std::pair{world(edge(t,a)),world(edge(t,b))};});
        };
        band(Paint{f(.04f),f(tone),f(tone+.05f),.87f,width*2.4f}.surface(Skin,.1f,.92f),0,1.17f);
        band(Paint{f(tone-.12f),f(tone+.17f),f(tone+.38f),.6f,width*1.9f}.surface(Skin,-.95f,.14f),-.72f,.03f);
        band(Paint{f(.22f),f(tone+.33f),f(.94f)}.surface(Polished,-.98f,-.74f),-.82f,-.69f);
        pen(f(.03f),width*.094f,c.a,c.b,c.c,c.d);
        pen(f(.83f),width*.052f,c.at(.1f),c.b,c.c,c.at(.98f));
        if(stripe){
            float t=.64f;
            for(int i=0;i<3;i++){
                float v=t+i*.052f;
                pen(f(tone+.23f-i*.1f),width*.112f,edge(v-.05f,.02f),edge(v,.38f),edge(v+.06f,.91f),edge(v+.16f,1));
            }
            pen(light(),width*.092f,edge(.57f,-.53f),edge(.65f,-.86f),edge(.89f,-.76f),c.d);
            pen(Paint{f(.68f),f(.92f),coat.aura}.surface(Ember),width*.054f,
                edge(.65f,.88f),edge(.76f,.96f),edge(.83f,.87f),c.d);
        }
    }
    void tail(){
        const P end=rig.rearPaw+delta[motion::Tail];
        for(int j=0;j<11;j++){
            float t=(j%2?1:-1)*(5-j/2)*.2f;
            P p=rig.hip+P{31*t,-26},q=end+P{159*t,29-127*fabsf(t)+(j/2%2?15.f:0.f)};
            flight({p,mix(p,q,.55f)+P{5*t,17},q+P{-22*t,-47},q},24,.20f+.10f*cosf(t*9),true);
        }
    }
    void wing(float sign){
        origin=rig.shoulder;
        zoom={sign,1};
        const float spread=1+val(motion::Fan);
        P sweep=delta[motion::Wing];
        P root{15,-4};
        P elbow{86+sweep.x*.32f,-58+sweep.y*.27f};
        P wrist{155+sweep.x*.84f,-108+sweep.y*.62f};
        // The flight tips travel furthest in a downstroke. The secondaries
        // near the torso stay coupled to the elbow and cover the armpit.
        auto tip=[&](float t){
            return P{(250.f+196*t-235*t*t+9*cosf(t*11*3.14159f))*spread,-205.f+336*t+sweep.y*((sweep.y>0?1.12f:.60f)-.36f*t)};
        };
        if(film.wear)film.wear->web=true;
        for(int j=11;j>=0;j--){
            float t=j/11.f;
            P p=mix(wrist,root,.88f*t),q=tip(t);
            flight({p,p+P{69+21*t,35+51*t},q+P{-83+38*t,97-128*t},q},20+3*t,.24f+.09f*t,true);
        }
        if(film.wear)film.wear->web=false;
        for(int j=9;j>=0;j--){
            float t=j/9.f;
            P p=mix(wrist,root,.2f+.65f*t);
            P q=mix(p,tip(.08f+t*.92f),.78f);
            flight({p,p+P{50,26+24*t},q+P{-41,78-111*t},q},21,.33f+.044f*t,true);
        }
        for(int j=8;j>=0;j--){
            float t=j*.125f;
            P p=mix(wrist,root,.25f+.61f*t);
            P q=mix(p,tip(.22f+t*.78f),.59f);
            flight({p,p+P{25,23},q+P{-10,27-42*t},q},18,.67f-.19f*t);
        }
        Curve arm{root,elbow+P{1,43},wrist+P{-47,-17},wrist};
        stroke({f(.1f),f(.27f),f(.39f),1},arm,57,57,43,12);
        for(int j=7;j>=0;j--){
            float t=j*.125f;
            P p=arm.at(t);
            P end=p+P{56+9*t,78-73*t};
            lock({p+P{0,-18},p+P{46,-13},end+P{-17,-7},end},28,.31f+.28f*t,.74f);
            lock({p+P{-8,-3},p+P{31,-33},p+P{42,-10},p+P{64,38-56*t}},20,.61f+.15f*t,.88f);
        }
        // Alula around the leading wrist. A jagged filament connects the
        // inner faces of the two gilded quills.
        P a=elbow+P{-26,14},b=wrist+P{-13,16},d=wrist+P{29,-68};
        lock({a,a+P{20,-99},b+P{-18,-16},d},24,.65f,.99f);
        lock({a,a+P{26,-78},b+P{-38,-27},wrist+P{-6,-75}},17,.4f,.9f);
        lock({a,elbow+P{8,-71},wrist+P{2,-4},wrist+P{65,-45}},16,.21f,.84f);
        P base=wrist+P{-22,-1},fork=wrist+P{44,54};
        P spark=wrist+P{18,49};
        P end=mix(elbow+P{99,98},tip(.65f),.4f);
        // Gold and ion-blue lightning is part of the plumage. Lay it over
        // the shorter coverts so the outer silhouette still reads as wings.
        auto bolt=[&](P p,P q,float w,float taper,Paint rim,Paint core){
            P t=(q-p).normal();
            Curve seg{p,mix(p,q,.31f)+t*3,mix(p,q,.7f)+t*5,q};
            stroke(rim,seg,w,w*1.33f,w*1.09f,taper*w);
            stroke(core,seg,w*.56f,w*.61f,w*.40f,w*taper*.5f);
        };
        lock({base,wrist+P{54,20},wrist+P{-12,42},end},29,.13f,.45f);
        lock({base,wrist+P{6,40},wrist+P{18,39},fork+P{43,15}},19,.27f,.61f);
        bolt(base,fork,8,.69f,ink,gilded());
        bolt(fork,spark,6,.83f,ink,gilded());
        bolt(spark,end,7,0,ink,gilded());
        P start=base+P{17,-31},bend=fork+P{23,0},notch=spark+P{28,6};
        bolt(start,bend,3,.2f,f(.42f),light());
        bolt(bend,notch,2,.6f,f(.42f),light());
        bolt(notch,end+P{38*spread,-24},3,0,f(.42f),light());
        lock({a,wrist+P{9,-12},wrist+P{6,-23},d},13,.96f,1);
        pen(gilded(),4,a,wrist+P{9,-12},wrist+P{6,-23},d);
        pen(sun,1.9f,base+P{6,10},base+P{11,19},fork+P{-28,-19},fork);
        pen(sun,1.9f,spark,spark+P{7,9},mix(spark,end,.74f),end);
        origin={};zoom={1,1};
    }
    void torso(){
        const P s=rig.shoulder,h=rig.hip;
        oval({f(.24f),f(.47f),f(.04f),1},h+P{0,-26},87,105);
        for(float sign:{-1.f,1.f}){
            origin=h;zoom={sign,1};
            for(int j=5;j>=0;j--){
                float k=j/5.f;
                P p{63*k,-38},q{22+61*k,88-61*k};
                lock({p,p+P{37,29},q+P{-5,-23},q},24,.25f+.15f*k,.55f);
                lock({p,p+P{30,32},q+P{11,-61},q+P{0,-29}},19,.51f,.71f);
            }
            origin=s;
            for(int i=0;i<5;i++){
                float u=i*.25f;
                P p{81-8*u,-23-33*u},q{0,117-74*u};
                lock({p,p+P{16,79},q+P{20,-17},q},31,.2f+.086f*i,.74f);
                lock({p,p+P{26,67},q+P{58,-43},q+P{33,-8}},22,.30f+.062f*i,.79f);
            }
        }
        zoom={1,1};
        origin=s;
        for(float sign:{-1.f,1.f}){
            zoom.x=sign;
            pen(ink,9,{0,95},{42,70},{32,27},{96,8});
            pen(gilded(),6,{0,95},{42,70},{32,27},{96,8});
            pen(sun,2,{0,91},{39,70},{39,28},{93,8});
        }
        zoom={1,1};
        oval(ink,{0,77},16,25);
        oval(gilded(),{0,77},13,22);
        oval(Paint{f(.3f),f(.05f),coat.aura}.surface(Polished),{0,77},10,17);
        oval(light(),{0,77},6,13);
        oval(f(1),{-2,72},3.6f,5);
        origin={};
    }
    void foot(float sign,P ankle,float size){
        P thigh=rig.hip+P{sign*34,-3};
        P heel=mix(thigh,ankle,.82f)+P{sign*9,-7};
        stroke({f(.12f),f(.06f),f(.27f),.74f},{thigh,thigh+P{sign*10,15},heel,ankle},32,33,16,12);
        for(int i=0;i<4;i++){
            float u=sign*(22-i*11);
            P tip=heel+P{u,-9};
            lock({thigh,thigh+P{u,-20},tip+P{u*.75f,0},tip+P{u*.34f,27}},16,.39f+.08f*i,.78f);
        }
        const float k=size*(1+val(motion::Claw));
        origin=ankle;zoom={sign*k,k};
        oval({amber,gold,copper,.91f},{-3,3},21,16);
        for(float side:{1.f,-1.f,0.f}){
            P a{side*12,-2},b{side*25-7,8+side*side*3},c{side*32-10,27-(side*side)*7+side*3};
            Curve toe{a,b+P{3,-16},b+P{1,-8},c};
            stroke(ink,toe,10,10,13,8);
            stroke(gilded(),toe,9,10,11,6);
            for(float t:{.35f,.55f,.73f}){
                P v=toe.normal(t);
                P p=toe.at(t);
                pen(copper,1.7f,p-v*8,p-v*3+P{2,-3},p+v*5+P{0,-3},p+v*9);
            }
            oval({sun,gold,copper},c,9,8);
            P end=c+P{-16.f+side,32-8*side*side};
            Curve hook{c,c+P{-13,7},c+P{-28,22},end};
            stroke(ink,hook,9,14,6,0);
            stroke(Paint{f(.48f),f(.22f),f(.82f)}.surface(Polished),hook,6,10,3,0);
            pen(f(.99f),2.2f,c+P{-3,-4},c+P{-16,-1},c+P{-29,16},end);
        }
        zoom={1,1};origin={};
    }
    void eye(float side){
        // The orbital shadow sweeps behind the brow. Blink compresses the
        // iris against the lid without changing the rest-surface bindings.
        float open=1-.97f*val(motion::Blink);
        shape({f(.19f),ink,f(.37f),.83f},{6,1},{28,-27},{48,-2},{99,-32},
              {19,52},{62,11});
        pen(f(.04f),11,{3,6},{48,-23},{56,10},{101,-32});
        for(int i=0;i<4;i++){
            float y=i*5;
            pen(f(.23f+i*.13f),4,{32,17+y},{53,19+y},{61,-1+y},{95,-8+y});
        }
        P center{34,4+6*(1-open)};
        oval(ink,center,23,21*open,-5);
        oval(gilded(),center,18.8f,17.7f*open,-1);
        oval(f(.06f),center,16,16*open);
        oval(Paint{RGB(0x0072b0),coat.aura,RGB(0xcefff2)}.surface(Ember),center,14.5f,14.5f*open);
        P pupil=center+P{-3-2.5f*side,3*open};
        oval(ink,pupil,8,11.3f*open);
        oval(Paint(f(1)).surface(Ember),pupil+P{4*side,.92f*open},3.4f,3.35f*open);
        oval(light(),pupil+P{-5*side,9*open},2.2f,1.6f*open);
        // Downturned lid aligns to the orbital shadow.
        shape({f(.11f),f(.02f),f(.43f)}, {5,8},{8,-25},{39,-41},{80,-32},
              {21,12},{52,-1});
    }
    void brow(){
        shape({f(.02f),f(.11f),ink}, {6,9},{25,-29},{59,-39},{88,-36},
              {22,6},{49,-7});
        lock({{1,4},{31,-39},{81,-30},{104,-62}},18,.79f,.92f);
        lock({{8,8},{26,-31},{67,-15},{83,-53}},11,.93f,1);
        pen(ink,4,{8,9},{41,-5},{41,-7},{77,-28});
        pen(sun,2.7f,{9,5},{34,-6},{55,-12},{71,-27});
        pen(light(),2,{44,11},{68,3},{72,-6},{93,-14});
    }
    void beak(){
        float gape=val(motion::Jaw);
        P hinge{34,28},lip{-24,44+37*gape};
        bill=world(lip);
        // A lower mandible recedes behind the hook as the gape closes.
        shape(ink,hinge,{-46,-13},{-68,18},lip,{29,41+48*gape},{-9,61+44*gape});
        shape({ink,RGB(0x68152c),RGB(0xd43a42)},hinge,{-7,32},{-50,14},lip,{24,41+44*gape},{-2,60+31*gape});
        shape({copper,RGB(0xf47651),RGB(0xa91d3d)},hinge,{7,40},{-10,24+46*gape},lip,{30,33+23*gape},{-7,53+20*gape});
        shape({copper,amber,gold,.84f},hinge,{17,36+26*gape},{-15,41+35*gape},lip,{21,48+41*gape},{-22,58+40*gape});
        pen(sun,2,hinge,{17,43+29*gape},{-12,55+31*gape},lip);
        // Recurved upper bill, shaded in sections along the tomial edge.
        P hook{-35,75};
        shape(ink,hook,{-76,39},{-42,-10},hinge,{-30,40},{8,50});
        shape({copper,amber,RGB(0xbc6018),.65f},hook,{-65,36},{-45,-3},hinge,
              {-32,36},{5,47});
        shape({sun,gold,amber,.81f},hook,{-64,27},{-26,-3},hinge,
              {-40,28},{-15,29});
        shape({RGB(0xae5013),gold,RGB(0xe18a1c),.85f},{-48,35},{-42,17},{-25,-28},{8,1},
              {-22,15},{-6,38});
        shape({RGB(0xfff3ab),gold,RGB(0xd17222)}, {-50,42},{-46,6},{-22,-22},{9,3},
              {-35,13},{-13,27});
        pen(sun,4,hook,{-71,22},{-18,1},{-6,1});
        pen(ink,3,hook,{-31,34},{11,53},hinge);
        pen(sun,2,{-39,57},{-35,35},{13,43},hinge);
        pen(RGB(0xefe9a3),1.8f,{-47,23},{-28,-7},{-12,0},{-3,-4});
        oval(amber,{-14,17},10,6,-4);
        oval(copper,{-14,16},9,4,-4);
        oval(ink,{-13,15},6,3,-4);
        pen(sun,1.8f,{-23,20},{-11,17},{-5,17},{-4,11});
    }
    void face(){
        origin=pivot=rig.head;
        float angle=val(motion::Roll)*.01745329252f;
        axis={cosf(angle),sinf(angle)};
        const float s=rig.scale;
        zoom={s,s};
        oval({f(.82f),f(.86f),f(.33f),1},{0,1},79,81);
        for(float side:{-1.f,1.f}){
            zoom.x=side*s;
            // Long paired crown feathers sweep behind the face.
            P crest{110*rig.spread,-119*rig.height};
            flight({{24,-12},{34,-88},crest+P{-22,54},crest},21,.34f,true);
            lock({{2,-17},{29,-76},crest+P{-8,67},crest+P{7,12}},13,.83f,.98f);
            lock({{31,-11},{56,-82},crest+P{8,83},crest+P{33,40}},13,.46f,.89f);
            for(int i=5;i>=0;i--){
                float t=i*.2f;
                P a{7+31*t,44-66*t},q{42+99*t,109-118*t};
                lock({a,a+P{12,49},q+P{-24,-23},q},27,.17f+.25f*t,.61f);
                lock({a,a+P{14,49},q+P{-4,-27},q+P{-8,-12}},24,.44f+.22f*t,.87f);
                lock({a,a+P{11,39},q+P{-19,-22},q+P{-23,-22}},21,.77f+.16f*t,1);
            }
            for(int i=6;i>=0;--i){
                float t=i/6.f;
                P p{16+8*t,25-46*t},q{44+66*t,64-93*t};
                lock({p,p+P{11,33},q+P{-29,-12},q},15,.94f-.18f*t,.79f);
            }
            lock({{2,-43},{54,-83},{81,-37},{115,-79}},26,.78f,1);
            lock({{1,-31},{39,-63},{67,-21},{94,-74}},25,.91f,1);
        }
        zoom.x=s;
        for(int j=-2;j<=2;j++){
            float x=j*17.f;
            lock({{0,0},{x,-29},{x+4,-38},{x*1.54f+34,-86+fabsf(x)*.53f}},23,.59f+.11f*j,.81f);
        }
        lock({{0,-7},{-7,-40},{17,-33},{24,-99}},23,.87f,1);
        lock({{0,-12},{-22,-43},{-8,-57},{-14,-83}},13,.91f,.99f);
        // Small swept diadem over the cere.
        for(float side:{-1.f,1.f}){
            P edge{57*side,-68};
            pen(gilded(),6,{0,-25},{13*side,-47},{36*side,-36},edge);
            pen(sun,2,{0,-25},{13*side,-47},{36*side,-36},edge);
        }
        origin.x-=7*s;
        for(float side:{-1.f,1.f}){
            zoom.x=s*(side>0?1.04f:-.93f);
            eye(side);brow();
        }
        zoom.x=s;
        pen(gilded(),5,{-4,-17},{-5,-33},{7,-48},{14,-76});
        pen(light(),2,{0,-21},{-5,-33},{9,-55},{14,-71});
        oval(gilded(),{1,-36},9,15,2);
        oval(Paint{f(.21f),f(.38f),coat.aura}.surface(Polished),{1,-36},6,11,2);
        oval(light(),{1,-34},4,6,2);
        oval(f(1),{3,-40},2,3);
        origin.x+=7*s;origin.y+=12*s;
        zoom={.87f*s,.96f*s};
        beak();
    }
    void draw(){
        tail();wing(-1);wing(1);torso();
        foot(-1,rig.farPaw,.94f);
        foot(1,rig.nearPaw,1.05f);
        face();
    }
};
