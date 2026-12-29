// Scarlet hunting bat. The hand carries four trailing fingers and a curved
// thumb. Each vein, frill and fold uses the moving skin's own coordinates.
#pragma once
struct Bloodbat: Creature {
    P bite{};
    P jawTip()const{return bite;}
    const RGB ink=0x0e061b, grape=0x2c0e32, wine=0x801039,
              scarlet=0xee2346, pink=0xff8375, honey=0xffcb8a,
              pearl=0xfffaec, brass=0xcd8256;
    void talon(Curve c,float r){
        stroke(ink,c,r+1.6f,r*1.08f,r*.44f,0);
        stroke(Paint{0x8d5165,0xb898aa,0xfbdfce,.85f}.surface(Polished),c,r,r*.95f,r*.4f,0);
        auto ridge=[&](float t,float k){return c.at(t)+c.normal(t)*(k*r*(1-t));};
        shape(Paint{brass,pearl,0xfff0cb}.surface(Polished),
              ridge(0,.52f),ridge(.28f,1.16f),ridge(.68f,1.15f),c.d,
              ridge(.15f,-.44f),ridge(.74f,-.07f));
        pen(ink,1.2f,ridge(0,-.4f),ridge(.29f,.03f),ridge(.61f,-.22f),c.d);
    }
    void garnet(P p,float r){
        oval(ink,p,r*1.3f,r*1.71f);
        oval(Paint{honey,0x9b4d50,brass,1}.surface(Polished),p,r*1.19f,r*1.55f);
        oval(grape,p,r,r*1.36f);
        oval(Paint{0x5c082c,coat.aura,honey,.4f}.surface(Ember),p,r*.83f,r*1.19f);
        oval(Paint(pearl).surface(Ember),p-P{r*.26f,r*.52f},r*.21f,r*.33f,r*.08f);
        pen(pearl,r*.09f,p-P{.54f*r,-.42f*r},p+P{0,.9f*r},p+P{r*.54f,r*.75f},p+P{r*.56f,-.13f*r});
    }
    void wing(float side){
        origin=rig.shoulder;zoom={side,1};
        const P beat=delta[motion::Wing];
        const float fan=val(motion::Fan);
        const P wrist={211+beat.x,-157+beat.y};
        const P elbow={148+beat.x*.71f,-38+beat.y*.61f};
        const P root={44,31};
        const Curve arm{wrist,wrist+P{-13,36},elbow+P{21,-29},elbow};
        const Curve armBase{elbow,elbow+P{-42,45},root+P{23,-42},root};
        auto ray=[&](float x,float y,float k,float bend){
            const P t{x*(1+fan*k),y+beat.y*(.33f+.73f*k)-102*fan*k-185*val(motion::Reach)*k};
            return Curve{wrist,mix(wrist,t,.3f)+P{bend,-33},mix(wrist,t,.7f)+P{bend*.5f,-39},t};
        };
        Curve hand[]={ray(300,91,1,58),ray(261,114,.82f,21),
                      ray(202,151,.6f,-6),ray(138,169,.32f,-26),
                      {wrist,elbow+P{24,4},{89,76},{37,106}}};
        if(film.wear)film.wear->web=true;
        film.sweep(Paint{wine,0x611139,grape,.42f}.surface(Web),35,[&](float t){
            auto bone=t<.68f?arm.at(t/.68f):armBase.at((t-.68f)/.32f);
            return std::pair{world(bone),world(hand[4].at(t))};
        });
        for(int i=0;i<4;i++){
            // The five rib endpoints meet in a crown of scalloped edges.
            auto skin=[&](float t,float u){
                P v=mix(hand[i].at(t),hand[i+1].at(t),u);
                float arc=(i==3?.24f:.183f)*4*u*(1-u)*t*t*t*t;
                return mix(v,wrist,arc)+P{0,-7*u*(1-u)};
            };
            for(int j=0;j<30;j++){
                float a=j/30.f,b=(j+1)/30.f,q=a+b-1;
                float light=(.34f+.66f*(1-q*q))*(1-.103f*i);
                float pleat=.94f+.05f*cosf(q*11)+.02f*cosf(q*19);
                auto tint=[&](RGB dark,RGB hot){return mix(dark,hot,light*pleat);};
                Paint web{tint(ink,wine),tint(grape,RGB(0xd31e47)),tint(wine,RGB(0xff7359)),.06f};
                film.sweep(web.surface(Web,a*1.64f-.82f,b*1.64f-.82f),25,[&](float t){
                    return std::pair{world(skin(t,a)),world(skin(t,b))};
                });
            }
            for(float u:{.24f,.79f}){
                float s=.5f-u;
                auto a=skin(.21f,u),b=skin(.54f,u+.09f*s),d=skin(.87f,u+.5f*s);
                pen({wine*1.2f,scarlet,pink},1.7f,a,skin(.37f,u-.21f*s),b,d);
                pen({grape,wine,scarlet},2.1f,a,skin(.37f,u-.24f*s),b,skin(.92f,u-.11f*s));
                pen(wine*.96f,1.3f,b,skin(.6f,u-.15f*s),skin(.71f,u-.37f*s),skin(.76f,u-.5f*s));
            }
            film.sweep(Paint{wine,pink,scarlet}.surface(Web),21,[&](float t){
                return std::pair{world(skin(1,t)),world(skin(.984f,t))};
            });
        }
        if(film.wear)film.wear->web=false;
        for(int i=0;i<5;i++){
            auto c=hand[i];
            stroke(ink,c,16-i,10-i,4,0);
            stroke({ink,f(.23f),wine,.73f},c,13-i,9-i,3,0);
            pen({f(.76f),f(.49f),scarlet},3,c.a,c.b+P{6-i*.7f,-11},c.c+P{4,0},c.d);
            pen({grape,scarlet,pink},1.4f,c.a,c.b-P{12-i*2.f,-5},c.c-P{5,-6},c.d);
            P p=c.d;
            talon({p-P{0,11},p+P{0,0},p-P{2,-8},p-P{6,-17}},4.1f);
        }
        // Fluted forearm and the free thumb. A short ridge hooks back from
        // the leading edge of the wing, separate from the stretched skin.
        for(Curve c:{armBase,arm}){
            stroke(ink,c,21,20,19,21);
            stroke({f(.47f),f(.27f),f(.12f),1,26},c,18,19,16,18);
            pen({pearl,f(.53f),brass},4,c.a,c.b-P{16,10},c.c-P{19,10},c.d);
            pen({f(.69f),f(.4f),wine},3,c.a,c.b-P{8,1},c.c-P{5,1},c.d);
        }
        oval({f(.47f),f(.25f),ink,.7f},elbow,21,21);
        pen({f(.81f),f(.45f),grape},6,wrist-P{18,1},wrist-P{24,-34},elbow-P{15,18},elbow-P{8,7});
        pen({brass,honey,scarlet},2,wrist-P{17,0},wrist-P{22,-39},elbow-P{13,17},elbow-P{6,7});
        for(int j=0;j<4;j++){
            float a=j*9.f;
            lock({elbow+P{-32,a*.45f},elbow+P{-15,a-21},
                  elbow+P{-8,a-9},elbow+P{16,-36+a}},10,.45f-.046f*j,.68f-.052f*j);
        }
        for(int j=0;j<5;j++){
            float u=.20f+j*.135f;
            P a=arm.at(u),b=a+P{-16,-19};
            lock({a+P{-3,8},b+P{-8,13},b+P{-4,0},b+P{-5,-15}},10,.43f-.041f*j,.79f-.063f*j);
        }
        talon({wrist+P{12,4},wrist+P{40,-3},wrist+P{48,-20},wrist+P{59,-45}},13);
        talon({wrist-P{4,0},wrist-P{12,26},wrist-P{0,46},wrist+P{25,-65}},18);
        for(int i=-1;i<=1;i++){
            float x=i*21.f;
            lock({wrist+P{0,4},wrist+P{x*.9f,-10},wrist+P{x*.77f,-21},wrist+P{x*.86f+7,-34}},12,.47f,.74f);
        }
        garnet(wrist,10);
    }
    void body(){
        const P s=rig.shoulder,h=rig.hip;
        const P tip=rig.rearPaw+delta[motion::Hip]+delta[motion::Tail];
        zoom={1,1};origin={};
        stroke({ink,f(.36f),ink,1,28},{s,s+P{0,34},h-P{0,22},h},95,138,78,69);
        for(float side:{-1.f,1.f}){
            origin=h;zoom={side,1};
            P tail{(tip.x-h.x)*side,tip.y-h.y+22};
            shape({f(.3f),wine,grape,.9f},{77,-17},{58,16},{13,46},tail,{9,9},tail*.34f);
            pen({brass,scarlet,pearl},3,{75,-17},{56,18},{13,46},tail);
            for(int i=0;i<5;i++){
                float x=16*i;
                lock({{x*.6f,-68},{74-x*.2f,-42},{64-x*.7f,-5},{65-x*.65f,2+.64f*x}},
                     21,.31f+.025f*i,.51f-.03f*i);
            }
            for(int i=0;i<8;i++){
                float a=i*13.f;
                lock({{39,-128+a},{62,-88+a*.6f},{103,-82+a},{142-.79f*a,-112+a*1.55f}},
                     23-i*1.1f,.48f-.039f*i,.69f-.029f*i);
            }
            pen(brass,5,{0,32},{42,14},{49,11},{73,-8});
            pen(pearl,2,{0,30},{42,12},{49,9},{73,-10});
        }
        garnet({0,32},13);
    }
    void foot(float side){
        origin=rig.hip;zoom={side,1};
        const P p=side>0?rig.nearPaw:rig.farPaw;
        const P end{(p.x-origin.x)*side,p.y-origin.y};
        const P joint=rig.hock-rig.hip+delta[motion::Hip]+(end-P{103,43})*.53f;
        const float k=1+val(motion::Claw);
        stroke({ink,f(.24f),f(.16f),1,28},{{35,-21},{81,-78},joint-P{0,16},joint},52,43,32,25);
        stroke({f(.32f),f(.13f),grape,1},{joint,joint+P{11,20},end-P{7,19},end},25,26,20,21*k);
        for(int i=0;i<4;i++){
            float a=i*11.f;
            lock({joint+P{-48,-20+a},joint+P{-17,-47+a},joint+P{5,-34+a*.8f},joint+P{20,-57+a}},19,.31f+i*.038f,.58f);
        }
        origin=p;zoom={k*side,k};
        oval({f(.19f),f(.4f),grape,1},{0,-5},29,24);
        for(int j:{-1,2,0,1}){
            float x=(j-.5f)*17.f,u=5-std::abs(x)*.49f;
            P toe{x,u};
            oval({f(.14f),f(.55f),f(.07f),1},toe,11,14,-2);
            talon({toe,toe+P{x*.6f,11},toe+P{x*.5f,36},toe+P{-.1f*x-13,44}},8.2f);
        }
    }
    void ear(){
        float turn=delta[motion::Wing].y*.10f+val(motion::Reach)*39;
        P tip={119*rig.spread+turn,-198*rig.height+turn*.65f};
        const P base={57,8};
        Curve front{base,{-10,-128},{85,-101},tip};
        Curve back{base,{182,-35},{115,-113},tip};
        shape({ink,f(.37f),f(.66f),1,29},base,front.b,front.c,tip,back.b,back.c);
        P point=tip+P{-6,24};
        shape({grape,wine,scarlet,.76f},base,{12,-121},{79,-93},point,{165,-38},{109,-103});
        shape({ink,grape,wine,.8f},{67,-26},{33,-95},{75,-98},point+P{-7,27},{135,-55},{116,-84});
        stroke({f(.25f),f(.59f),f(.82f),.72f},front,5,13,8,0);
        stroke({f(.12f),f(.28f),pink},back,14,9,4,0);
        pen({scarlet,pink,honey},4,base,{12,-121},{79,-93},point);
        pen({grape,scarlet,pink},5,base,{165,-38},{109,-103},point);
        for(int i=0;i<6;i++){
            float a=i*13.f;
            P b{55+a*.42f,-64-a*.95f};
            P c{111+a*.08f,-66-a*1.04f};
            pen({ink,wine,scarlet},3,b,b+P{18,19},c+P{-4,19},c);
        }
        for(int i=0;i<4;i++){
            float t=.20f+.094f*i;
            P a=back.at(t);
            lock({a-P{12,2},a+P{8,2},a+P{9,-16},a+P{20,-27}},
                 11-i*1.6f,.39f+i*.015f,.58f);
        }
        for(int j=0;j<6;j++){
            float a=j*8.f;
            lock({{58+a*.36f,-26},{57+a*.61f,-59},{96-a*.31f,-48},{105-a*.8f,-92+a*.51f}},
                 10,.54f-.039f*j,.74f-.045f*j);
        }
    }
    void eye(){
        const float k=.84f-.80f*val(motion::Blink);
        P start{12,13},end{76,-14};
        auto almond=[&](Paint m,float h,float u){
            shape(m,start+P{u,0},{19+u,9-21*h*k},{44,3-17*h*k},end-P{u,0},
                {26+u,9+20*h*k},{58,6+13*h*k});
        };
        almond(ink,1.84f,-6);
        almond(Paint{wine,coat.aura,scarlet}.surface(Ember),1.27f,-1);
        almond(Paint{honey,0xffb729,coat.aura}.surface(Ember),.84f,3);
        oval(Paint{scarlet,0xff8a19,0xffe48a}.surface(Ember),{38,5},12.2f,12.1f*k,-2);
        oval(ink,{38,5},4.3f,14.5f*k,1.3f);
        pen(Paint(honey).surface(Ember),1.85f,{26,3},{26,4+11*k},{41,7+17*k},{51,7-7*k});
        oval(Paint(pearl).surface(Ember),{32,3-2*k},3.f,3.2f*k,-1);
        oval(Paint(pearl).surface(Ember),{47,4+2*k},1.4f,1.2f*k);
        pen({grape,wine,scarlet},2.5f,{17,18},{45,23+13*k},{62,8},{83,-4});
        stroke(ink,{{7,14},{13,9-31*k},{52,2-21*k},{85,-29}},1,13,10,0);
        lock({{8,8},{13,-19-9*k},{52,-3-18*k},{82,-43-8*k}},11,.62f,.8f);
        lock({{9,5},{28,-27},{45,-32},{53,-59}},10,.46f,.69f);
        pen({brass,pink,pearl},2,{9,4},{18,-13-18*k},{58,-21},{77,-50});
    }
    void mouth(){
        const float g=val(motion::Jaw),b=85+g*42;
        const P corner{68,27};
        shape({f(.37f),f(.26f),ink,1},{-76,21},{-68,b+33},{65,b+33},{76,21},{-23,26},{27,26});
        for(float side:{-1.f,1.f}){
            zoom.x=side*rig.scale;
            P chin{0,b+15};
            for(int i=0;i<5;i++){
                float a=i*7.f;
                lock({chin+P{a,-12},chin+P{a,-4},chin+P{a+5,-a*.48f},chin+P{a+8,15-a*.48f}},
                     12,.43f-.033f*i,.56f-.027f*i);
            }
            shape({ink,grape,ink,.8f},corner,{55,b},{32,b+14},{0,b+8},{-29,0},{-13,49});
            pen({f(.3f),f(.59f),f(.47f)},6,corner,{58,b},{32,b+19},chin);
        }
        oval({ink,0x290522,0x6e102e},{0,(b+42)*.5f},43,(b-33)*.52f);
        oval({wine,scarlet,0xb4123a,.9f},{0,b-7-g*4},29,9+g*5);
        pen({wine,pink,scarlet},2,{-22,b-6},{-12,b-23},{-7,b-12},{1,b-17});
        for(float side:{-1.f,1.f}){
            zoom.x=side*rig.scale;
            P c{0,b+3};
            pen({ink,grape,wine},7,c,{42,b},{47,b-20},corner);
            pen({scarlet,wine,ink},3.4f,c,{29,b-2},{43,b-29},corner);
            pen({pink,scarlet,wine},2.3f,{1,b-8},{9,b-23-5*g},{18,b-12-8*g},{26,b-11});
            pen({wine,scarlet,grape},4.5f,{0,50},{26,64},{35,49},{55,43});
            talon({{23,b},{32,b-7},{31,b-16},{29,b-25}},6);
            talon({{11,b+2},{16,b-3},{13,b-9},{13,b-14}},4);
            for(int i=0;i<3;i++){
                P a{5.5f+i*10.4f,46-i*1.6f};
                talon({a,a+P{0,8},a+P{0,12},a+P{-2,16.f-i}},5.8f);
            }
            talon({{60,29},{62,47},{58,58},{51,68}},7);
            talon({{44,41},{52,66},{39,88},{24,99}},11.6f);
            pen({honey,pearl,brass},2.5f,{46,42},{50,58},{44,77},{31,90});
            pen({pearl,honey,brass},1.6f,{52,40},{58,70},{40,87},{32,94});
        }
        bite=world({0,b});
    }
    // Paired muzzle pads and a fleshy horseshoe nose, with a central lancet.
    void snout(){
        for(float side:{-1.f,1.f}){
            zoom.x=side*rig.scale;
            stroke({f(.29f),f(.51f),f(.36f),.9f,30},{{2,38},{21,58},{36,19},{70,25}},13,17,12,0);
            lock({{19,42},{29,23},{44,30},{59,14}},9,.61f,.75f);
            lock({{7,45},{20,28},{44,40},{57,23}},7,.63f,.81f);
            stroke({ink,grape,ink},{{-1,49},{22,61},{39,29},{71,26}},3,5,4,0);
            pen({grape,pink,scarlet},1.9f,{0,52},{22,66},{39,34},{71,29});
            for(int i=0;i<3;i++){
                P a{30.f+i*7,41.f-i*5};
                oval(f(.14f),a,1.2f,1.35f);
                pen(f(.73f),.68f,a,a+P{25,-8},a+P{44,-4},a+P{63,15.f-i*5});
            }
        }
        oval({0x280f28,0x512039,0x1a0b21,.53f},{0,29},30,20);
        shape({0xac465c,0x7c3753,0x35162c,.88f},{0,-17},{-7,5},{-34,32},{0,42},{7,5},{34,32});
        for(float side:{-1.f,1.f}){
            zoom.x=side*rig.scale;
            stroke({ink,wine,grape},{{3,31},{11,23},{23,21},{26,33}},6,12,9,2);
            oval(ink,{13,32},9,5.8f,-4);
            pen({pink,0xe68079,wine},3.5f,{3,31},{6,23},{25,17},{27,35});
            pen({grape,scarlet,f(.33f)},3,{31,28},{34,47},{20,42},{8,48});
            pen({pink,brass,ink},2.3f,{2,-14},{7,7},{20,19},{11,22});
            pen({grape,f(.53f),ink},2.3f,{0,11},{13,15},{19,7},{29,22});
            pen({grape,f(.5f),ink},1.7f,{0,6},{13,9},{17,4},{26,15});
        }
        pen({brass,pink,grape},2.8f,{0,-13},{2,8},{0,10},{0,30});
    }
    void face(){
        const float a=val(motion::Roll)*.017453293f;
        origin=pivot=rig.head;axis={cosf(a),sinf(a)};
        for(float side:{-1.f,1.f}){
            zoom={rig.scale*side,rig.scale};
            ear();
        }
        oval({f(.54f),f(.28f),f(.11f),1,44},{0,0},99,85);
        for(float side:{-1.f,1.f}){
            zoom.x=rig.scale*side;
            for(int j=0;j<9;j++){
                float u=j*12.f;
                lock({{54,-41+u},{88,-30+.8f*u},{113,-30+u},{134-4.f*j,-61+u*1.7f}},
                     20-j*.9f,.36f+.065f*rnd(),.54f+.07f*rnd());
            }
            for(int j=0;j<7;j++){
                float u=j*9.f;
                lock({{60,-27+u},{75,-22+u},{103,-29+1.24f*u},{118-2.f*j,-43+u*1.95f}},
                     13,.52f-.028f*j,.74f-.041f*j);
            }
            for(int i=0;i<6;i++){
                float u=i*8.f;
                lock({{11+u,-44},{20+u,-82},{52+u,-75+u*.55f},{53+u,-110+u*.89f}},
                     16,.49f-.031f*i,.72f-.038f*i);
            }
            lock({{0,-16},{27,-67},{9,-92},{29,-128}},20,.58f,.76f);
            for(int i=0;i<5;i++){
                float t=6*i;
                lock({{81-t*.6f,31+t},{108-t*.5f,16+t},{103-t*.4f,33+t},{119-t,69+t*1.4f}},7,
                     .46f-.022f*i,.7f-.036f*i);
            }
        }
        lock({{-8,-38},{19,-68},{-12,-90},{4,-118}},16,.51f,.78f);
        for(float side:{-1.f,1.f}){
            zoom.x=rig.scale*side;
            pen({brass,honey,brass},4,{0,-15},{21,-36},{18,-49},{29,-92});
            eye();
            lock({{6,-20},{11,-24},{25,-24},{34,-42}},5,.53f,.6f);
            pen({pink,brass,ink},1.8f,{25,27},{39,23},{59,20},{81,1});
            lock({{25,20},{39,15},{59,25},{84,-6}},4,.36f,.68f);
        }
        garnet({0,-46},12);
        mouth();
        snout();
    }
    void draw(){
        for(float side:{-1.f,1.f})wing(side);
        body();
        for(float side:{-1.f,1.f})foot(side);
        face();
    }
};
