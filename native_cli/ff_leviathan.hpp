#pragma once
// Crowned abyssal cephalopod. All eight arms have independent curved spines.
// Rail counts stay constant while the controls move, including during the lash.
struct Leviathan: Creature {
    RGB night=0x070d29,amber=0xf59c3c,pearl=0xffebb0,bronze=0x9c5238;
    P jawTip()const{return world({0,82+val(motion::Jaw)*30});}
    Paint glow()const{return Paint(coat.aura).surface(Ember);}
    void blade(P a,P b,P c,P d,float r,float v,bool gilt=false){
        P u=(c-a).normal()*r,w=(d-b).normal()*(r*.74f);
        auto s=[&](Paint m,float x,float y){shape(m,a,b+u*x,c+w*x,d,b+u*y,c+w*y);};
        s(night,-1.21f,1.21f);
        s(gilt?Paint{bronze,amber,pearl}:Paint{f(v-.23f),f(v),f(v+.4f),.8f},-1,1);
        s(gilt?Paint{amber,pearl,RGB(0xfffcea)}:Paint{f(v),f(v+.26f),f(1)},-.98f,.02f);
        pen(gilt?bronze:f(.16f),r*.13f,a,b+u*.14f,c+w*.1f,d);
        pen(Paint(gilt?pearl:f(v+.44f)).surface(Polished),1.3f,a,b-u*.44f,c-w*.33f,d);
    }
    using Chain=std::array<P,7>;
    void arm(const Chain &j,float width,float shade,float curl){
        auto spine=[&](float t){
            float u=t*6;
            int i=min(5,int(u));
            P a=j[i],b=j[i+1];
            Curve c{a,a+(b-j[max(0,i-1)])*(.19f),b-(j[min(6,i+2)]-a)*(.19f),b};
            return c.at(u-i);
        };
        auto edge=[&](float t,float across){
            P n=(spine(min(1.f,t+.002f))-spine(max(0.f,t-.002f))).normal();
            return spine(t)+n*(curl*across*width*(1-t)*(.98f+.29f*t));
        };
        auto layer=[&](Paint m,float a,float b){
            film.sweep(m,72,[&](float t){return std::pair{world(edge(t,a)),world(edge(t,b))};});
        };
        layer(night,-1.07f,1.07f);
        layer({f(.09f),f(shade),f(.79f),.9f,15},-1,1);
        layer({f(.26f),f(shade+.26f),f(.93f)},-.91f,-.37f);
        layer({f(.1f),f(shade+.13f),f(.3f)},-.68f,-.26f);
        layer({f(.45f),coat.aura,f(.87f)},-.67f,-.61f);
        layer({RGB(0x291535),RGB(0x843654),RGB(0xff9b71)},.27f,.99f);
        layer({RGB(0x51315a),RGB(0xf98167),pearl},.28f,.36f);
        layer({f(.37f),f(.74f),f(1)},-.99f,-.948f);
        layer({f(.23f),f(.38f),f(.6f)},.09f,.16f);
        int ridges=int(9*density);
        for(int i=0;i<ridges;i++){
            float a=.12f+i*.068f*(9.f/ridges);
            P p=edge(a,-.44f),q=edge(a+.025f,-.34f),v=edge(a+.052f,-.34f);
            pen(f(.17f),2,p,q,v,edge(a+.061f,-.46f));
            pen(f(shade+.35f),1.3f,p,q,v,edge(a+.044f,-.56f));
        }
        for(int i=0;i<14;++i){
            float t=.12f+i*.056f;
            P a=edge(t,.68f),end=edge(t+.041f,.69f);
            float w=width*(1-t)*.20f;
            stroke(night,{a,a,end,end},w*.74f,1.5f*w,1.5f*w,.64f*w);
            P b=mix(a,end,.26f),c=mix(a,end,.79f);
            stroke({pearl,RGB(0xff9969),bronze},{a,b,c,end},w*.63f,w*1.14f,1.15f*w,w*.26f);
            pen(RGB(0x4c1d41),w,b,b,c,end);
            P rim=mix(b,c,.5f),gleam=mix(rim,edge(t+.02f,.83f),.55f);
            oval(pearl,gleam,.33f*w,.2f*w);
            pen(f(shade+.23f),1.45f,edge(t,-.21f),edge(t+.015f,-.23f),edge(t+.03f,-.12f),edge(t+.04f,.17f));
        }
    }
    void aft(float s){
        origin=rig.shoulder;zoom={s,1};
        auto w=delta[motion::Wing],t=delta[motion::Tail];w.y+=s*t.x*.6f;
        float wave=17*s;
        arm({P{59,47},P{144,68},P{226,11}+w*.32f,P{243,-120+wave}+w*.48f,P{184,-180+wave}+w*.75f,
             P{142,-140+wave}+w*.76f,P{176,-111+wave}+w*.85f},36,.41f,1);
        arm({P{85,65},P{177,32},P{222,-23-wave}+t*.32f,P{281,9-wave}+t*.34f,
             P{269,85}+t*.54f,P{216,80}+t*.68f,P{236,51}+t*.85f},38,.32f,-1);
        arm({P{10,59},P{104,94},P{177,156+s*6},P{255,143},P{245,93}+w*.15f,
             P{182,84}+t*.3f,P{191,122}+t*.54f},47,.49f,-1);
    }
    void fore(float s){
        origin=rig.shoulder;zoom={s,1};
        float a=val(motion::Claw),raise=sat(-a*4),lash=sat(a*2);
        P anchor=s>0?rig.nearPaw:rig.farPaw;
        P tip{(anchor.x-origin.x)*s,anchor.y-origin.y};
        P drift=delta[s>0?motion::Near:motion::Far];
        drift.x*=s;
        tip.y-=58;
        Chain j{{{42,17},{115,49},{145,128},{102,177},{39,156+10*s},{35,112+7*s},tip+P{4,-1}}};
        Chain wind{{{42,17},{107,72},{170,101},{245,73},{275,-24},{246,-110},tip+P{-98,-87}}};
        Chain hit{{{42,17},{128,-10},{211,65},{148,149},{10,169+13*s},{-91,146+42*s},tip+P{-72,68+44*s}}};
        for(int i=1;i<=6;i++){
            P d=i<6?drift*(i*.06f):P{};
            j[i]=mix(mix(j[i]+d,wind[i],raise),hit[i],lash);
        }
        arm(j,45,.51f,-1);
    }
    // Fluted, swept-back fins frame the mantle, clear of the eye bulbs.
    void crown(float s){
        zoom.x=s*rig.scale;
        float sp=rig.spread,h=rig.height;
        if(film.wear)film.wear->web=true;
        for(int i=4;i>=0;i--){
            float y=i*30.f;
            P tip{155-i*5.f,-101+y*1.34f};
            shape({f(.14f),f(.45f-i*.04f),f(.81f),.7f,13}, {52,-36+y*.31f},
                  {117,-56+y*.5f},{132,-61+y},tip,{122,12+y*.5f},{118,-57+y});
            pen(f(.75f-i*.03f),2.8f,{65,-35+y*.33f},{116,-52+y*.5f},{124,-61+y},tip);
            pen(f(.23f),3,{68,-25+y*.43f},{124,-41+y*.48f},{124,-53+y},tip);
        }
        if(film.wear)film.wear->web=false;
        // Gilded horns emerge behind the mantle.
        P tip{136*sp,-144*h};
        Curve horn{{55,-17},{90,-52},{129,-62},tip};
        stroke(night,horn,25,25,13,0);
        stroke({bronze,amber,pearl,.92f,23},horn,22,21,12,0);
        pen(bronze,5,{64,-17},{92,-48},{126,-80},tip);
        pen(pearl,4,{53,-37},{76,-64},{132,-73},tip);
        for(int j=0;j<4;j++){
            float t=.29f+j*.11f;
            P c=horn.at(t),v=horn.normal(t)*((1-t)*21);
            pen(bronze,2,c-v,c+P{-7,4},c+P{-4,8},c+v);
        }
        blade({29,-50},{54,-73},{81,-80},{84*sp,-153*h},20,.56f);
    }
    void mantle(){
        // Overlapping arcs roll the light from the dome to the deep side folds.
        zoom.x=rig.scale;
        oval(night,{0,-36},97,108);
        oval({f(.92f),f(.36f),f(.055f),.95f,21},{0,-36},94,105);
        oval({f(.78f),f(.48f),f(.19f),.9f,16},{-4,-54},80,85);
        float gape=val(motion::Jaw);
        oval(night,{0,48+gape*15},67,51+gape*16);
        oval({f(.05f),RGB(0x531939),RGB(0x1b0724)}, {0,53+gape*11},38,30+gape*22);
        for(float side:{-1.f,1.f}){
            zoom.x=side*rig.scale;
            shape({f(.75f),f(.52f),f(.16f),.94f,15},{1,-141},{92,-135},{84,-64},{72,-27},
                  {58,-123},{47,-57});
            pen(f(.82f),3,{15,-138},{60,-122},{65,-86},{65,-69});
            pen(f(.26f),3.6f,{9,-134},{39,-114},{47,-78},{37,-42});
            shape({f(.15f),f(.38f),f(.09f),1,20},{3,-98},{9,-61},{21,-64},{6,-25},
                  {51,-106},{53,-92});
            shape({f(.34f),f(.56f),f(.23f),1,15},{4,-93},{8,-64},{17,-53},{7,-28},
                  {35,-106},{49,-98});
            pen(f(.8f),2.4f,{8,-78},{16,-85},{37,-89},{36,-104});
            for(int j=0;j<3;++j){
                float t=8*j;
                P d{5,-39+t*.63f};
                pen(f(.23f),4,{51,-107+t},{50,-73+t},{19,-75+t},d);
                pen(f(.62f),1.6f,{52,-105+t},{51,-71+t},{19,-73+t},d);
            }
            // A short circlet hugs the skull, away from the gaze.
            shape({bronze,amber,pearl,.8f}, {0,-84},{52,-107},{56,-114},{86,-151},
                  {37,-91},{69,-106});
            pen(pearl,2.5f,{0,-84},{44,-105},{56,-114},{86,-151});
            for(int j=0;j<4;j++){
                float y=j*11;
                P c{74+6*sinf(j*.8f),-92+y};
                oval(f(.25f),c,5-j*.45f,7-j*.65f,-1);
                oval(glow(),c+P{.5f,1},3-j*.42f,4.3f-j*.54f,-1);
            }
        }
        zoom.x=rig.scale;
        blade({0,-78},{0,-105},{-3,-141},{0,-178*rig.height*length},24,.63f);
        oval(night,{0,-102},12,18);
        oval(amber,{0,-102},10.5f,17);
        oval({f(.6f),f(.18f),f(.42f)},{0,-102},9,15);
        oval(glow(),{-1,-98},5.5f,7);
        oval(pearl,{-3,-108},2.4f,3.8f);
    }
    void eye(float s){
        zoom.x=s*rig.scale;
        float open=1-.985f*val(motion::Blink);
        P c{58,-5};
        // Raised eyes, ringed in soft folds. The cuttlefish's undulating pupil
        // flattens with its iris on the blink frame.
        oval(night,c,49,42,-10);
        oval({f(.65f),f(.36f),f(.14f),.87f},c,47,40,-10);
        oval(night,c,40,34,-8);
        oval({f(.38f),f(.14f),f(.5f)},c,36.5f,30,-8);
        oval(night,c,35,28,-8);
        auto iris=[&](float x,float y){return P{58+x,-5-.19f*x+y*open};};
        oval(Paint{RGB(0x70242a),RGB(0xff8228),RGB(0xdb430f),.84f}.surface(Ember),
             c,31,24*open,-6);
        oval(Paint{RGB(0xc63f17),amber,RGB(0xffef8c)}.surface(Ember), c,27,21*open,-5);
        for(int i=0;i<16;i++){
            float a=.17f+i*.184f,x=cosf(a),y=sinf(a);
            pen(i%3?amber:pearl,1.4f*open,iris(17*x,10*y),iris(22*x,12*y),
                iris(23*x,16*y),iris(26*x,20*y));
        }
        oval(Paint{RGB(0xe06719),RGB(0xffdf65),pearl}.surface(Ember),iris(-4,1),17,17*open,-3);
        for(float k:{-1.f,1.f}){
            P a=iris(-3,-4),b=iris(27*k,-10);
            shape(night,a,iris(14*k,-1),iris(19*k,-1),b,iris(11*k,8),iris(22*k,9));
        }
        oval(night,iris(-5,1),9.4f,14.5f*open,-1.4f);
        oval(Paint(RGB(0xfffbe1)).surface(Ember),iris(-5-4*s,1),3.6f,3.5f*open,-.64f);
        oval(pearl,iris(-4+6*s,7),1.6f,1.7f*open,-.31f);
        // Hood and under-eye creases follow the globe, never the crown points.
        shape({f(.21f),f(.53f),f(.18f),.8f,25},{15,6},{11,-39},{77,-70},{106,-23},
              {33,20-29*open},{85,-16-23*open});
        pen(night,5,{16,7},{33,21-29*open},{85,-15-23*open},{106,-23});
        pen(f(.79f),4,{16,2},{30,-42},{86,-55},{102,-29});
        pen(f(.29f),3,{15,5},{41,-18},{74,-50},{104,-26});
        pen(f(.78f),2.8f,{12,0},{35,-11},{82,-50},{104,-25});
        for(int j=0;j<3;j++){
            float t=j*6;
            pen(f(.63f),2.4f,{18,-8-t},{39,-17-t},{44,-37-t},{89,-39-t*.41f});
        }
        pen(f(.63f),3.5f,{17,6},{32,44},{95,28},{98,-8});
        pen(f(.075f),3,{22,22},{44,51},{102,26},{101,-17});
        pen(f(.65f),1.9f,{41,42},{89,43},{102,15},{103,2});
    }
    void feedingArm(float s,bool outer){
        zoom.x=s*rig.scale;
        float g=val(motion::Jaw),sway=delta[motion::Tail].x*.26f*s;
        // Thicker at the root. Inner and outer palps coil in opposite directions.
        P root=outer?P{78,27}:P{15,23};
        P mid=outer?P{101+14*g,77-18*g}:P{41+21*g,67-4*g};
        P end=outer?P{146+sway+11*g,53-40*g}:P{87+sway+30*g,99+13*g};
        Curve a{root,root+P{21,-4},mid+P{13,-17},mid};
        Curve b{mid,mid+P{-23,30},end+P{outer?-5.f:-19.f,outer?68.f:54.f},end};
        float w=outer?14:19;
        stroke(night,a,w+3,w+5,w,w*.73f+2);
        stroke(night,b,w*.73f+2,w*.53f+2,w*.6f,0);
        stroke({f(.29f),f(.62f),f(.37f),1,13},a,w,w+2,w*.93f,w*.73f);
        stroke({f(.37f),f(.63f),f(.92f),.92f},b,w*.73f,w*.57f,w*.42f,0);
        for(int j=0;j<2;j++){
            Curve c=j?b:a;
            float z=outer?-1:1;
            P n=c.normal(.3f)*w*z;
            auto edge=[&](float t){return c.at(t)+c.normal(t)*(z*w*(j?.73f*(1-t):1-.27f*t));};
            pen({bronze,RGB(0xdb6271),pearl},j?3.5f:5.f,edge(.03f),edge(.31f)+n*.23f,edge(.73f),edge(1));
            pen(f(.88f),j?1.6f:2.7f,c.a,c.b-n*.34f,c.c-n*.3f,c.d);
            pen(f(.31f),j?1.4f:2.1f,c.a,c.b+n*.35f,c.c+n*.49f,c.d);
            for(int k=0;k<4;k++){
                float t=.15f+k*.16f;
                P v=c.normal(t)*w*z*(j?.73f*(1-t):1-.27f*t);
                pen(f(.43f),1.4f,c.at(t)-v*.5f,c.at(t+.08f)-v*.1f,c.at(t+.05f)+v*.2f,c.at(t)+v*.4f);
            }
            for(int i=0;i<4;i++){
                float t=.14f+i*.21f,r=(j?2.9f:4.7f)*(1-.42f*t);
                P cup=edge(t);
                oval(RGB(0x3a1635),cup,r+1,r+.8f);
                oval({pearl,RGB(0xe98e7b),bronze},cup,r,r*.91f);
                oval(RGB(0x5f1e37),cup,r*.52f,r*.54f);
            }
        }
    }
    void feeler(float side){
        zoom.x=side*rig.scale;
        float g=val(motion::Jaw);
        P root{28,56+12*g},tip{28+32*g+side*delta[motion::Tail].x*.32f,142+side*7};
        Curve c{root,{59+23*g,95},{-13+25*g,113+24*g},tip};
        stroke(night,c,14,16,6,0);
        stroke({f(.23f),f(.58f),f(.82f),1,14},c,12,12,5,0);
        pen(f(.22f),3,root,c.b+P{-7,0},c.c,tip);
        pen(f(.76f),1.6f,root,c.b+P{5,0},c.c+P{4,0},tip);
        for(int j=0;j<6;j++){
            float t=.21f+j*.115f;
            P p=c.at(t)+c.normal(t)*(8*(1-t));
            oval(f(.21f),p,3*(1-t)+1,4*(1-t)+1);
            oval(coat.aura,p,2*(1-t),2.7f*(1-t));
        }
    }
    void mouth(){
        zoom.x=rig.scale;
        float g=val(motion::Jaw);
        P chin{0,82+30*g};
        // A lower cutting edge and soft inner folds move together on the jaw.
        float drop=g*30;
        oval({RGB(0x1b081a),RGB(0x5f183b),RGB(0xb94642)}, {0,50+18*g},34,21+12*g);
        pen(RGB(0xe57769),4,{-23,70+drop},{-12,65+drop},{7,54+drop},{27,68+drop});
        for(float side:{-1.f,1.f}){
            zoom.x=side*rig.scale;
            feeler(side);
            shape({f(.15f),f(.52f),f(.12f),1},chin,{40,81+drop},{38,67+drop},{58,45},
                  {8,67+drop},{21,68+drop});
            pen(f(.75f),2.7f,chin,{36,70+drop},{30,63+drop},{54,47});
            shape({RGB(0xac442f),RGB(0xff9874),RGB(0x5b1738)}, {0,71+drop},{20,62+drop},{31,66+drop},{38,38},
                  {13,76+drop},{41,70+drop});
            for(int j=0;j<3;j++){
                float x=10+j*8,y=71+drop-j*j*2;
                shape({RGB(0x984532),amber,pearl}, {x,y},{x-6,y-5},{x-4,y-6},{x-5,y-14-j},
                      {x+5,y-3},{x+2,y-7});
            }
            P tip{0,56+drop};
            shape({f(.25f),RGB(0x97583e),pearl},chin,{17,79+drop},{22,75+drop},tip,
                  {0,73+drop},{0,66+drop});
            shape({f(.39f),f(.21f),f(.05f),.97f}, {0,-21},{17,-17},{12,20},{37,41},
                  {-3,-11},{-6,21});
            pen(f(.75f),2,{5,-8},{9,17},{21,19},{32,26});
            feedingArm(side,true);
            feedingArm(side,false);
            shape({f(.06f),RGB(0x36223c),RGB(0xd09168),.9f}, {0,15},{41,17},{30,48},{0,68},
                  {0,43},{0,59});
            pen(amber,3.4f,{1,18},{38,20},{28,51},{0,68});
            pen(f(.4f),5,{0,20},{20,20},{25,34},{19,43});
            pen(pearl,2,{3,22},{29,28},{19,55},{0,68});
            pen(f(.55f),3,{3,21},{16,16},{32,17},{36,37});
        }
        zoom.x=rig.scale;
        pen(RGB(0xedd09b),3,{0,27},{-4,37},{-3,57},{0,68});
    }
    void draw(){
        for(float s:{-1.f,1.f})aft(s);
        origin={};zoom={1,1};
        oval({f(.5f),f(.22f),f(.06f),1},rig.shoulder,129,102);
        oval({f(.5f),f(.18f),f(.05f),1},rig.hip,104,72);
        for(float s:{-1.f,1.f}){
            origin=rig.hip;zoom={s,1};
            for(int i=3;i>=0;i--){
                float y=11+i*17;
                blade({-3,y},{34,y-12},{52,y-31},{71+4.f*i,y-60},18,.48f-.03f*i);
                pen(f(.85f),2,{1,y-1},{34,y-14},{52,y-32},{65+4.f*i,y-56});
            }
        }
        for(float s:{-1.f,1.f})fore(s);
        origin=pivot=rig.head;
        float angle=val(motion::Roll)*.017453293f;
        axis={cosf(angle),sinf(angle)};
        zoom={rig.scale,rig.scale};
        for(float s:{-1.f,1.f})crown(s);
        mantle();
        for(float s:{-1.f,1.f})eye(s);
        mouth();
    }
};
