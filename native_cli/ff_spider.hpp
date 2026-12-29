// A frontal, eight-legged ambush predator. Every segment is constructed from
// the animated coxa, knee and foot positions, including the curved scythe tips.
#pragma once
struct Spider: Creature {
    const RGB brass=0xd89568, ivory=0xffecbc, ruby=0xa40f4a;
    P jawTip()const{return world({-14-48*val(motion::Jaw),97});}
    Paint gem(float k=1)const{return Paint{ruby,coat.aura*k,ivory*k}.surface(Ember);}
    void tine(P a,P b,float radius,float bend,bool tooth=false){
        P v=(b-a).normal()*(bend*radius);
        Curve c={a,mix(a,b,.34f)+v,mix(a,b,.77f)+v*.68f,b};
        stroke(f(0),c,radius+1,radius*1.03f,radius*.36f,0);
        Paint shell=tooth?Paint{f(.18f),brass,ivory,1}:Paint{f(.13f),f(.49f),f(.88f),1};
        stroke(shell.surface(Polished),c,radius*.88f,radius*.9f,radius*.25f,0);
        auto flank=[&](float t,float h){return c.at(t)+c.normal(t)*(h*radius*(1-t));};
        pen(tooth?ivory:f(.8f),radius*.16f,flank(0,-.6f),flank(.28f,-.92f),flank(.72f,-.48f),b);
        pen(f(.09f),radius*.15f,flank(0,.37f),flank(.28f,.08f),flank(.72f,.5f),b);
    }
    // Ridged chitin. Curvature and edge highlights follow the tangent.
    void shell(P root,P tip,float w,float arc,float light,bool rim=false){
        auto xy=[&](float t,float u){return mix(root,tip,t)+(tip-root).normal()*(u*w);};
        auto a=xy(.06f,arc-1.19f),b=xy(.5f,arc-1.1f);
        auto c=xy(.16f,arc+1.74f),d=xy(.76f,arc+.65f);
        shape({f(.04f),f(light*.58f),f(.04f),.82f},root,a,b,tip,c,d);
        shape(Paint{f(.1f),f(light),f(.47f),.9f}.surface(Polished),root,a,b,tip,xy(.07f,arc+.14f),xy(.5f,arc-.2f));
        pen(rim?brass:f(light+.14f),w*.13f,root,a,b,tip);
        pen(rim?ivory:f(light+.28f),w*.039f,root,a,b,tip);
        pen(f(.1f),w*.12f,root,xy(.15f,arc+.08f),xy(.61f,arc-.21f),tip);
        pen(f(light+.03f),w*.062f,root,xy(.08f,arc+.32f),xy(.55f,arc+.05f),tip);
        pen(f(.04f),w*.13f,root,c,d,tip);
    }
    void cuticle(P a,P b,float w,float lean){
        P n=(b-a).normal()*w;
        pen(f(.08f),w*.29f,a,mix(a,b,.64f)+n*lean,b+n*.4f,b);
        pen(f(.68f),w*.075f,a,mix(a,b,.63f)+n*lean,b+n*.5f,b);
        pen(f(.48f),w*.12f,a-n*.28f,mix(a,b,.48f)+n*(lean-.6f),b-n*.1f,b);
    }
    void eye(P p,float r,float tilt,float slit=1){
        oval(f(.02f),p,r*1.24f,r*.93f,tilt);
        oval(Paint{ruby,coat.aura,f(.54f)}.surface(Ember),p,r,r*.79f*slit,tilt);
        oval(Paint{coat.aura,ivory,coat.aura}.surface(Ember),p,r*.73f,r*.52f*slit,tilt*.67f);
        oval(white(),p+P{-r*.25f,-r*.24f*slit},r*.23f,r*.17f*slit);
    }
    Paint white()const{return Paint(RGB(0xfff7ee)).surface(Ember);}
    void fringe(Curve bone,float size,float curl){
        int n=int(density*6);
        for(int i=0;i<n;i++){
            float t=(i+rnd()*.9f)/n;
            P a=bone.at(t), v=bone.normal(t)*curl,along=v.normal()*-curl;
            P tip=a+(v*(.27f+.54f*rnd())+along*.75f)*(size*length);
            pen(f(.24f+.3f*rnd()),size*.13f,a,a+v*size*.47f,mix(a,tip,.5f)+v*size*.27f,tip);
        }
    }
    void leg(float side,int index){
        const auto s=rig.shoulder;
        const bool front=index==3;
        const float k=.63f+.14f*index;
        const P paw=side>0?rig.nearPaw:rig.farPaw;
        const P offset=delta[motion::Hock],hip=delta[motion::Hip];
        P knee,foot;
        if(front){
            knee=rig.hock;
            foot=paw;
        }else if(index==2){
            knee=P{586,184}+offset*.43f;
            foot=rig.rearPaw;
        }else if(index==1){
            knee=P{498,118}+offset*.26f;
            foot={498,347};
        }else{
            knee=P{431,87}+hip*.63f;
            foot={457,310};
        }
        if(side<0){knee.x=640-knee.x;if(!front)foot.x=640-foot.x;}
        origin=s;zoom={side,1};
        auto pos=[&](P p){return P{(p.x-s.x)*side,p.y-s.y};};
        const P root{62.f+6*index,-28.f+16*index};
        P joint=pos(knee),tip=pos(foot);
        const float split=val(motion::Claw);
        P bend=mix(root,joint,.38f)+P{-11,29};
        Curve bone{root,bend,bend+P{19,-8},joint};
        stroke(f(.021f),bone,28*k,18*k,20*k,12*k);
        stroke({f(.24f),f(.38f),f(.08f),1},bone,23*k,16*k,17*k,10*k);
        pen(f(.74f),2.4f*k,root,bend+P{0,-22},bend+P{9,-28},joint+P{1,-8});
        auto edge=[&](float t){return bone.at(t)-bone.normal(t)*(14*k);};
        fringe({edge(.12f),edge(.34f),edge(.51f),edge(.7f)},16*k,-1);
        cuticle(bone.at(.18f),bone.at(.62f),10*k,-.5f);
        for(int j=0;j<3;++j){
            P t=bone.at(.58f+j*.12f);
            tine(t,t+P{2.f+j*2,-31.f+4*j}*k,6*k,-.35f);
        }
        const P mid=mix(joint,tip,.58f)+P{(front?40.f:17.f)*k,front?-10.f:12.f};
        Curve outer{joint,mix(joint,mid,.43f)+P{13,-7},mid+P{0,-16},mid};
        stroke(f(.03f),outer,15*k,26*k,12*k,10*k);
        stroke({f(.09f),f(.49f*k),f(.11f),1},outer,12*k,22*k,10*k,9*k);
        P h=mid-joint;
        cuticle(joint,mid,13*k,-.5f);
        shell(mid,joint+P{-7,-16}*k,21*k,.48f,.58f*k,front);
        pen(Paint(coat.aura*.92f).surface(Ember),2.1f*k,mid,joint+h*.69f+P{-11,-5},joint+h*.31f+P{-11,-3},joint);
        oval({f(.37f),f(.18f),f(.04f)},mid,12*k,12*k);
        tine(mid,tip,(front?20.f:14.f)*k,-.97f,front);
        shell(mix(mid,tip,.36f)+P{9,1},mid+P{5,-6},14*k,.18f,.66f*k,true);
        tine(mid,mid+(tip-mid)*.57f+P{-11,-5},8*k,.34f);
        for(int j=0;j<2;++j){
            auto t=outer.at(.56f+j*.24f);
            tine(t,t+P{25,-29}*k,7*k,-.39f);
        }
        oval({f(.5f*k),f(.22f),f(.06f)},joint,23*k,23*k);
        shell(joint+P{-12,20}*k,joint+P{8+split*19,-54}*k,23*k,.42f,.67f*k,true);
        shell(joint+P{-15,14}*k,joint+P{-8,-29}*k,12*k,-.65f,.54f*k);
        eye(joint+P{3,-5}*k,8*k,-5*k);
    }
    void abdomen(){
        origin=rig.hip;
        zoom={1,1};
        oval(Paint{f(.65f),f(.37f),f(.02f),1,9},{0,0},115,130);
        for(float side:{-1.f,1.f}){
            zoom.x=side;
            // Outer plates can chip away. Preserve the eyes and load-bearing legs.
            if(film.wear)film.wear->web=true;
            for(int j=0;j<4;j++){
                const P start{26.f+j*9,78.f+j*9};
                const P top{64.f+j*27,-137.f+j*j*16};
                shell(start,top,58-j*4,.93f,.65f-.04f*j,true);
            }
            if(film.wear)film.wear->web=false;
            for(int j=0;j<3;j++){
                const float y=-80.f+28*j;
                cuticle({67,y+78},{124,y+8},9,-.2f);
                pen(gem(),3,{77,y+74},{97,y+47},{124,y+26},{124,y+8});
            }
            // A paired hourglass motif on the abdomen, visible above the head.
            shell({4,40},{86,-88},34,.39f,.56f);
            shape(gem(),{0,28},{8,-31},{32,-29},{68,-89},{43,-32},{64,-32});
            pen(ivory,2,{0,28},{25,-30},{47,-36},{68,-89});
            for(int i=0;i<3;++i){
                const float y=-73.f+23*i;
                pen(f(.95f),1.35f,{16,y+10},{41,y+28},{80,y+22},{102+i*7.f,y-1});
                pen(f(.77f),1.4f,{102+i*7.f,y-1},{125,y+12},{135,y+10},{139,y});
            }
            pen(f(.13f),11,{0,-35},{25,-62},{14,-95},{2,-114});
            eye({44,-80},8,-5);
            shell({3,0},{48,-124},24,.2f,.71f,true);
        }
        zoom.x=1;
        shell({0,-20},{0,-137},21,0,.6f);
        eye({0,-75},19,0);
        oval(f(.08f),{0,-75},3,14,-2);
        oval(white(),{-5,-80},3,3);
    }
    // The four eye pairs share one catchlight direction even as the face turns.
    void lens(P p,float r,float side,float lid=1){
        float h=r*.91f*lid;
        auto at=[&](float x,float y){return p+P{x*r,y*h};};
        oval({f(.13f),f(.06f),f(.49f),1},p,r*1.25f,r*1.12f,-.25f*r);
        oval(f(.007f),p,r*1.14f,r,-.19f*r);
        oval(Paint{f(.59f),ruby,coat.aura}.surface(Ember),p,r,h,-h*.15f);
        oval(Paint{f(.48f),f(.01f),ruby*.59f,.43f}.surface(Polished),at(0,-.065f),r*.91f,h*.82f,-h*.13f);
        oval(Paint{f(.08f),f(0),f(0)}.surface(Polished),at(.02f,.015f),r*.59f,h*.65f);
        pen(Paint{ruby,coat.aura,ivory}.surface(Ember),r*.10f*lid,
            at(-.85f,.37f),at(-.67f,1.1f),at(.51f,1.03f),at(.82f,.27f));
        pen(f(.74f),r*.125f*lid,at(-.82f,-.22f),at(-.47f,-.95f),at(.38f,-1.f),at(.72f,-.52f));
        oval(white(),at(-.25f*side,-.23f),r*.18f*lid,h*.110f,-.041f*r*side*lid);
        oval(f(.87f),at(-.48f*side,-.11f),r*.055f*lid,h*.067f);
    }
    void chelicera(float open){
        // A hairy basal segment rotating outwards carries a smooth hooked fang.
        const P root{27,15}, joint{30+24*open,49-9*open}, tip{14+48*open,97};
        Curve fang{joint,joint+P{16,19},tip+P{25,-5},tip};
        stroke(f(0),fang,20,16,8,0);
        stroke(Paint{f(.2f),brass,ivory,1}.surface(Polished),fang,18,13,6,0);
        pen(ivory,3.6f,joint+P{-8,0},joint+P{6,20},tip+P{20,-7},tip);
        pen(brass,1.3f,joint+P{9,3},joint+P{17,19},tip+P{23,-4},tip);
        const P bend=joint+P{8,-7};
        oval({f(.04f),f(.4f),f(.04f),1,24},bend,26,29,-6);
        for(int i=0;i<10;i++){
            const float x=i*4.4f-19;
            const P a=root+P{x*.68f,0},b=bend+P{x,19-x*x*.02f};
            lock({a,a+P{6,-2},b+P{5,-9},b},6,.46f-.00066f*x*x,.13f);
        }
        for(int i=0;i<14;i++){
            const P base=bend+P{rnd()*42-20,rnd()*13-7};
            pen(f(.17f+rnd()*.45f),.5f+rnd()*.9f,base,base+P{3,5},base+P{3,11},base+P{-6,17+rnd()*9});
        }
    }
    void palp(float open){
        P elbow{88+23*open,27-24*open},tip=elbow+P{-24+9*open,31+6*open};
        Curve arm{{55,9},{76,4},elbow+P{-6,-16},elbow};
        stroke({f(.06f),f(.49f),f(.19f),1,16},arm,20,15,12,9);
        oval({f(.47f),f(.31f),f(.08f),1,14},elbow,16,19,-7);
        tine(tip,tip+P{-17+9*open,18},6,-1.19f);
        stroke({f(.09f),f(.4f),f(.02f),1,22},{elbow,elbow+P{4,16},tip+P{6,-2},tip},12,15,15,6);
        for(int i=0;i<7;i++){
            const P a=elbow+P{i*4.f-12,-6},b=mix(elbow,tip,.78f)+P{i*4.f-13,7};
            lock({a,a+P{6,3},b+P{7,-2},b},4.5f,.37f+rnd()*.12f);
        }
    }
    void head(){
        origin=pivot=rig.head;
        float angle=val(motion::Roll)*.01745329252f;
        axis={cosf(angle),sinf(angle)};
        const float open=val(motion::Jaw),slit=1-.92f*val(motion::Blink);
        zoom={rig.scale,rig.scale};
        oval(f(0),{0,-13},108,75);
        oval({f(.67f),f(.22f),f(.03f),1,41},{0,-13},105,72);
        oval({ruby*.73f,f(.05f),f(0)},{0,35},37,29);
        for(float side:{-1.f,1.f}){
            zoom.x=side*rig.scale;
            // Tufts lie back on the cap and flare out over the lateral eyes.
            for(int i=0;i<20;i++){
                const float a=i*.105f;
                const P v{sinf(a)*rig.spread,-cosf(a)*rig.height};
                const P root{v.x*67,v.y*41-17},end{v.x*99,v.y*68-16};
                const P tip=end+(v+P{.33f,-.4f})*(7+rnd()*17);
                lock({root,root+v*23,end,tip},8+rnd()*5,.5f-a*.14f+rnd()*.09f);
            }
            for(int i=0;i<33;i++){
                float a=rnd()*1.98f;
                P n{sinf(a),-cosf(a)},p{n.x*96,n.y*62-17};
                pen(f(.45f+rnd()*.32f),.6f+rnd(),p-n*15,p+n*6,p+P{8,-10},p+n*11+P{11,-16});
            }
            for(int i=0;i<5;i++){
                const P root{4.f+4*i,25.f-2*i};
                tine(root,root+P{4*open-2,22.f+6*sinf(i*1.7f)},3.8f,-.43f);
            }
            palp(open);
            chelicera(open);
            for(int i=0;i<10;i++){
                const P root{45.f+rnd()*15,26.f+i*1.5f-6*open};
                pen(f(.28f+rnd()*.33f),1.f+rnd(),root,root+P{13,3},root+P{20,11},root+P{22+rnd()*17,23+rnd()*14});
            }
            for(int i=0;i<13;i++){
                const float a=i*6.f;
                P start{a,3-a*.18f},end{a+11,22-a*.19f+rnd()*10};
                lock({start,start+P{8,1},end+P{4,-4},end},7,.39f+rnd()*.15f);
            }
            lens({54,-48},7,side);
            lens({80,-36},8,side);
            lens({64,-14},12,side);
            lens({27,-8},21,side,slit);
            // A swept brow cuts across the inside corner of the larger eyes.
            shape({f(.24f),f(.10f),f(.02f),.74f},{1,-8},{14,-51},{22,-49},{50,-40},{18,-11},{31,-32});
            pen(f(.03f),3.2f,{1,-8},{18,-11},{31,-32},{50,-40});
            for(int i=0;i<8;i++){
                P a{3.f+i*4.f,-11-i*3.1f},b{i*5.f+10,-34-i*3.f-rnd()*12};
                lock({a,a+P{1,-10},b+P{-18,11},b},7,.36f+rnd()*.17f);
            }
        }
        zoom.x=rig.scale;
    }
    void draw(){
        for(int i=0;i<3;i++)for(float side:{-1.f,1.f})leg(side,i);
        abdomen();
        zoom={1,1};
        origin=rig.shoulder;
        oval({f(.4f),f(.2f),f(.03f),1},{0,0},112,75);
        for(float side:{-1.f,1.f}){
            zoom.x=side;
            shell({5,-18},{115,-79},28,.21f,.55f,true);
            for(int i=0;i<3;i++){
                const float t=i*17.f;
                shell({10+t,-29},{41+t*1.9f,-80+t*.9f},19,.56f,.42f);
            }
        }
        for(float side:{-1.f,1.f})leg(side,3);
        head();
    }
};
