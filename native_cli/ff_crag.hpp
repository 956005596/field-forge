// Basalt titan. A weight shift at the shoulders drives the two forelegs;
// the face, horns and jaw are a separate, rolling mount.
#pragma once
struct Crag: Creature {
    const RGB pitch=0x070a17, rust=0x803023, brass=0xcf7842, amber=0xffc059, ivory=0xffefbe;
    P jawTip()const{return world({0,117+val(motion::Jaw)*29});}
    Paint molten()const{return Paint(rust,coat.aura,ivory).surface(Ember);}
    void seam(P a,P b,P c,P d,float size){
        P path[]={a,b,c,d};
        for(int i=0;i<3;i++){
            P x=path[i],y=path[i+1];
            auto cut=[&](Paint m,float r){
                stroke(m,{x,mix(x,y,.2f),mix(x,y,.75f),y},i?r:0,r,r,i==2?0:r);
            };
            cut(pitch,size*1.97f);
            cut(Paint(rust),size*1.48f);
            cut(Paint(brass,coat.aura,amber).surface(Ember),size);
            cut(Paint(ivory).surface(Ember),size*.31f);
        }
    }
    // Broad lenticular slabs cut into independently lit bevels. The same
    // local coordinates are used by highlights and fissures as the slab moves.
    void slab(P a,P d,float w,float light,float arc=0,bool vein=false){
        P slope=(d-a).normal()*w;
        auto at=[&](float t,float u){
            return mix(a,d,t)+slope*(u+4*t*(1-t)*arc);
        };
        P root=at(-.04f,.17f),tip=at(1,.05f),peak=at(.32f,.12f);
        Paint mantle{f(light-.09f),f(light*.51f),f(.09f),.78f,15};
        shape(pitch,root,at(-.02f,-1.52f),at(.51f,-1.4f),tip,at(.03f,1.34f),at(.62f,1.32f));
        shape(mantle,root,at(.02f,-1.43f),at(.53f,-1.29f),at(.96f,.07f),at(.08f,1.26f),at(.55f,1.29f));
        shape({f(light+.06f),f(light*.97f),f(light-.35f),.71f,9},root,at(.01f,-1.43f),at(.55f,-1.25f),at(.88f,-.3f),peak,at(.61f,-.09f));
        shape({f(light+.19f),f(light),f(light*.64f),.82f},at(.39f,-.99f),at(.08f,-.98f),at(-.03f,-.56f),root,at(.29f,-.81f),at(.31f,-.2f));
        pen(f(light+.28f),w*.076f,root,at(.02f,-1.37f),at(.49f,-1.33f),at(.88f,-.3f));
        pen(f(light-.18f),w*.064f,peak,at(.26f,.9f),at(.32f,1.14f),at(.51f,.99f));
        shape({f(light+.09f),f(light-.04f),f(.22f)},at(.21f,-.66f),at(.39f,-.68f),at(.64f,-.56f),at(.79f,-.34f),at(.56f,-.34f),at(.48f,-.61f));
        pen(f(light+.08f),w*.039f,at(.25f,.29f),at(.42f,.32f),at(.61f,.18f),at(.86f,-.21f));
        pen(f(.11f),w*.065f,at(.49f,.92f),at(.58f,.85f),at(.48f,.48f),at(.79f,.51f));
        shape(f(.11f),at(.24f,-.74f),at(.23f,-.45f),at(.26f,-.44f),at(.31f,-.38f),at(.29f,-.52f),at(.28f,-.45f));
        // Small chips on the lit face. Seeded material positions are stable through articulation.
        for(int j=0;j<3;j++){
            float t=.29f+rnd()*.25f, offset=rnd()*.48f-.83f;
            shape({f(light-.32f),f(light-.18f),f(light+.12f)},
                  at(t,offset),at(t+.08f,offset+.037f),at(t+.11f,offset-.053f),at(t+.18f,offset+.05f),
                  at(t+.065f,offset+.11f),at(t+.12f,offset));
        }
        if(vein){
            for(float u:{0.f,.21f}){
                shape({f(.1f),f(.18f),f(.35f)},at(.39f+u,-.4f),at(.49f+u,-.19f),at(.55f+u,-.11f),at(.55f+u,.44f),at(.41f+u,-.12f),at(.48f+u,.38f));
                pen(f(light+.17f),w*.037f,at(.39f+u,-.4f),at(.49f+u,-.19f),at(.55f+u,-.11f),at(.55f+u,.44f));
            }
            seam(at(.11f,-.83f),at(.37f,-.44f),at(.53f,-.69f),at(.69f,-.31f),w*.045f);
            seam(at(.51f,-.74f),at(.69f,-.31f),at(.66f,-.08f),at(.88f,.29f),w*.037f);
            seam(at(.37f,-.44f),at(.32f,-.08f),at(.41f,.16f),at(.26f,.59f),w*.034f);
        }
    }
    // Amber spars grow outwards from cracks between the darker plates.
    void spar(P a,P d,float w){
        P cross=(d-a).normal()*w;
        auto u=[&](float t,float r){return mix(a,d,t)+cross*r;};
        shape(pitch,a-cross*.68f,u(.53f,-1.54f),u(.49f,-.99f),d,u(.07f,1.3f),u(.41f,1.61f));
        shape({rust,coat.aura,ivory,1},a,u(.12f,-1.52f),u(.44f,-.91f),d,u(-.08f,.12f),u(.49f,1.87f));
        shape(molten(),a,u(.43f,-.34f),u(.55f,.12f),d,u(.26f,.35f),u(.48f,1.38f));
        pen(ivory,w*.22f,u(.17f,-.52f),u(.46f,-.3f),u(.56f,-.26f),d);
        pen(Paint(ivory).surface(Ember),w*.1f,u(.3f,.65f),u(.56f,.78f),u(.63f,.31f),d);
    }
    // Swept horn with growth rings perpendicular to the tip tangent.
    void horn(Curve c,float w,bool pale=false){
        RGB shade=pale?RGB(0x7d5142):f(.12f),mid=pale?RGB(0xd0a679):f(.49f);
        RGB rim=pale?ivory:f(.91f);
        auto uv=[&](float t,float r){return c.at(t)+c.normal(t)*(w*r*(1-t*t));};
        stroke(pitch,c,w*1.12f,w*1.27f,w*.47f,0);
        stroke(Paint{shade,mid,rim,1,15}.surface(Polished),c,w,w*1.13f,w*.4f,0);
        shape({shade,mid,rim,1},uv(0,-.5f),uv(.31f,-.85f),uv(.58f,-.45f),c.d,uv(.34f,.3f),uv(.65f,-.04f));
        pen(rim,w*.14f,uv(.1f,-.61f),uv(.43f,-.93f),uv(.6f,-.53f),c.d);
        for(float t:{.1f,.21f,.32f,.42f,.52f,.61f,.69f}){
            float r=(1-t)*w*.11f;
            pen(shade*.52f,r,uv(t,-.82f),uv(t+.07f,-.53f),uv(t+.04f,.39f),uv(t,.8f));
            pen(rim,r*.53f,uv(t+.014f,-.79f),uv(t+.08f,-.49f),uv(t+.06f,.28f),uv(t,.64f));
        }
    }
    void foot(P center,float side,float k,float light){
        origin=center;
        zoom={side*k,k};
        oval({f(light),f(.19f),f(0),1},{0,-19},81,42);
        for(int i:{0,3,1,2}){
            float x=(i-1.5f)*36.f,y=6.f*(1.5f-std::abs(i-1.5f));
            P joint{x,y};
            oval(pitch,joint+P{0,-12},23,29);
            oval({f(light*.93f),f(.26f),f(.09f),1},joint+P{0,-13},21,26);
            pen(f(light+.095f),3,joint+P{-19,-9},joint+P{-19,-33},joint+P{-4,-42},joint+P{14,-26});
            P root=joint+P{0,-7},tip=joint+P{x*.16f-9,23};
            shape(pitch,root+P{-14,0},root+P{-28,16},tip+P{-4,-12},tip,root+P{16,-19},tip+P{31,-7});
            shape({f(.19f),f(light+.11f),ivory,.97f,9},root+P{-11,0},root+P{-25,14},tip+P{-4,-9},tip,root+P{14,-12},tip+P{25,-9});
            pen(ivory,2.8f,root+P{-3,-1},root+P{-13,8},tip+P{-1,-6},tip);
        }
    }
    void foreleg(float side){
        const P paw=side>0?rig.nearPaw:rig.farPaw;
        P shoulder=rig.shoulder+P{183*side,-3};
        P elbow={rig.hock.x*side+320*(1-side),rig.hock.y};
        origin={};zoom={1,1};
        stroke({f(.23f),f(.37f),f(.12f),1,18},{shoulder,elbow,elbow,paw},93,83,76,69);
        foot(paw,side,1+val(motion::Claw),.65f);
        origin=mix(elbow,paw,.66f);
        zoom={side,1};
        slab({-32,-59},{-80,50},38,.49f,-.21f);
        slab({35,-63},{84,29},38,.58f,.31f);
        slab({-5,-84},{19,42},65,.56f,-.14f,true);
        origin=elbow;
        // Only projecting rock lips can erode. The hinge and claws stay intact.
        if(film.wear)film.wear->web=true;
        slab({27,-52},{67,74},46,.56f,-.33f);
        if(film.wear)film.wear->web=false;
        slab({6,-53},{-34,68},59,.66f,-.14f,true);
        origin=shoulder;
        oval({f(.51f),f(.29f),f(.11f),1},{0,0},100,104);
        spar({66,36},{120,-68},23);
        if(film.wear)film.wear->web=true;
        slab({26,-60},{110,57},45,.64f,-.25f);
        slab({34,-79},{82,91},63,.58f,-.17f,true);
        if(film.wear)film.wear->web=false;
        spar({23,-51},{73,-137},24);
        slab({14,-87},{7,126},70,.67f,-.41f,true);
        slab({-52,-90},{-19,90},55,.74f,-.05f);
        slab({-31,-69},{-48,-134},53,.69f,.11f);
        spar({-12,-66},{15,-135},23);
        slab({-48,-73},{40,-54},40,.79f,-.14f);
        if(film.wear)film.wear->web=true;
        slab({-49,-60},{-71,-129},27,.64f,-.22f);
        slab({-33,-42},{-21,-115},28,.58f,-.39f);
        slab({-18,-38},{37,-99},27,.61f,-.4f);
        if(film.wear)film.wear->web=false;
        spar({29,-29},{67,-102},16);
        slab({59,-10},{72,-71},21,.61f,.16f);
    }
    void torso(){
        for(float side:{-1.f,1.f}){
            P footAt={320+side*(rig.rearPaw.x-320),rig.rearPaw.y};
            origin={};zoom={1,1};
            stroke({f(.3f),f(.16f),f(.04f),1},{rig.hip,rig.hip+P{104*side,61},footAt+P{12*side,-80},footAt},81,74,63,52);
            P hock=footAt+P{25*side,-91};
            stroke({f(.09f),f(.25f),f(.12f),1},{hock,hock+P{-8*side,32},footAt+P{0,-17},footAt},46,51,49,48);
            foot(footAt,side,.69f,.39f);
        }
        origin=rig.hip;zoom={1,1};
        oval({f(.64f),f(.12f),f(.01f),1},{0,43},198,164);
        for(float side:{-1.f,1.f}){
            zoom.x=side;
            if(film.wear)film.wear->web=true;
            slab({24,-40},{78,-145},53,.63f,.06f);
            slab({91,-55},{115,-124},42,.58f,.31f);
            if(film.wear)film.wear->web=false;
            spar({32,-48},{25,-152},28);
        }
        zoom={1,1};
        slab({-9,-122},{7,51},70,.72f,-.14f,true);
        origin=rig.shoulder;
        oval({f(.13f),f(.19f),pitch,1},{0,58},160,159);
        // Heavy overlapping adamant lobes form the vault of the neck.
        for(float side:{-1.f,1.f}){
            zoom.x=side;
            slab({47,-85},{144,-54},45,.45f,-.29f);
            slab({41,-39},{129,-10},41,.48f,-.24f,true);
            slab({38,9},{164,56},47,.35f,.04f);
        }
        zoom.x=1;
        slab({-1,-94},{-11,7},55,.51f,-.04f,true);
        // Rough fur protrudes through the gaps beneath the arched dorsal ridges.
        for(int j=-11;j<=11;++j){
            float x=j*8.f;
            P a{x,-68+std::abs(x)*.46f};
            P tip=a+P{x*.21f,-29-rnd()*55};
            lock({a,a+P{-10,-30},tip+P{16,4},tip},16,.34f+.31f*rnd());
        }
        for(float side:{-1.f,1.f}){
            zoom.x=side;
            for(float j:{0.f,1.f,2.f,3.f}){
                slab({113,117-32*j},{32,198-36*j},35,.46f,.23f,j==2);
            }
        }
        for(float side:{-1.f,1.f})foreleg(side);
    }
    void chin(){
        float open=val(motion::Jaw);
        zoom={rig.scale,rig.scale};
        oval(RGB(0x0f0719),{0,83+open*13},74,34+open*15);
        oval({RGB(0x441226),rust,brass},{0,94+open*15},55,15+open*12);
        float y=104+open*29;
        oval({f(.19f),f(.41f),f(.14f),1},{0,y},68,25);
        pen(f(.53f),5,{-53,y+5},{-32,y-6},{29,y-6},{53,y+5});
        for(float side:{-1.f,1.f}){
            zoom.x=side*rig.scale;
            for(int i=0;i<4;i++){
                float x=7+i*13.f;
                shape({brass,ivory,ivory},{x-7,y-17},{x-7,y-23},{x,y-22},{x+7,y-16},{x-6,y-10},{x+6,y-12});
            }
            horn({{55,y},{79,y-2},{92,y-23},{94,y-53}},12,true);
            slab({1,y+5},{42,y+34},17,.34f,.09f);
            for(int j=0;j<6;j++){
                float x=j*7.f;
                lock({{x+2,y+5},{x+6,y+12},{x+10,y+26},{x+7,y+50-x*.4f+8*rnd()}},9,.31f+.12f*rnd());
            }
        }
        zoom.x=rig.scale;
        slab({-3,y+7},{1,y+48},20,.47f,-.07f);
    }
    void eye(){
        float k=1-val(motion::Blink)*.96f;
        oval(pitch,{54,2},32,22,-11);
        shape({rust,brass,brass},{26,9},{45,6},{55,-10},{81,-10},{36,8+12*k},{69,-4+32*k});
        oval(Paint(rust,coat.aura,brass).surface(Ember),{54,4},21,11*k,-8);
        oval(Paint(ivory,RGB(0xfffbdc),coat.aura).surface(Ember),{53,4},14,9*k,-4);
        oval(pitch,{50,6},3.1f,7.6f*k,1);
        oval(Paint(RGB(0xffffff)).surface(Ember),{45,3},3.3f*k,2.2f*k,-1);
        pen(f(.13f),5,{24,6},{39,41},{78,18},{86,0});
        pen(f(.68f),2,{24,9},{41,43},{86,5},{104,1});
        shape({f(.23f),f(.18f),f(.32f)}, {26,7},{48,2},{84,-31},{95,-35},{47,9},{79,-22});
    }
    void muzzle(){
        zoom.x=rig.scale;
        oval({f(.49f),f(.27f),f(.01f),1},{0,46},61,48);
        oval(pitch,{0,67},67,35);
        oval({f(.35f),f(.23f),f(.05f),1,11},{0,65},64,32);
        for(float side:{-1.f,1.f}){
            zoom.x=side*rig.scale;
            oval({f(.47f),f(.18f),f(.1f),.9f},{39,61},27,25,-12);
            oval(pitch,{36,64},18,12,-10);
            shape(pitch,{17,80},{18,52},{62,35},{52,65},{28,79},{41,62});
            pen(f(.59f),4,{13,73},{13,52},{51,29},{61,55});
            pen(f(.45f),3,{52,58},{54,69},{42,70},{35,74});
            pen(f(.49f),3,{4,76},{18,56},{25,46},{42,42});
            pen(f(.41f),4,{0,85},{15,89},{31,87},{59,73});
            pen(f(.07f),4,{3,80},{5,89},{1,91},{0,96});
            pen(f(.26f),4,{16,96},{31,91},{56,91},{67,73});
            shape({f(.18f),f(.27f),f(.16f)}, {48,31},{76,16},{88,57},{66,84},{61,31},{71,64});
        }
        zoom.x=rig.scale;
        oval(f(.12f),{0,35},33,19);
        pen(f(.44f),3,{-30,48},{-20,57},{16,62},{33,44});
        pen(f(.07f),4,{-23,55},{-10,63},{19,65},{22,53});
        horn({{1,40},{-5,18},{-7,7},{-9,-28}},23,true);
    }
    void head(){
        origin=pivot=rig.head;
        float angle=val(motion::Roll)*.01745329252f;
        axis={cosf(angle),sinf(angle)};
        zoom={rig.scale,rig.scale};
        oval({f(.49f),f(.19f),f(.08f),1},{0,-11},119,105);
        for(float side:{-1.f,1.f}){
            zoom.x=side*rig.scale;
            // Flared ears, pale growth rims and wide sweeping horns.
            shape({f(.48f),pitch,f(.56f)}, {79,-9},{105,-43},{137,-25},{168,-34},{123,46},{145,-33});
            pen(f(.79f),4,{97,-21},{131,-31},{141,-18},{168,-34});
            for(float j:{0.f,1.f,2.f,3.f}){
                slab({61+j*6,16-j*28},{79+j*28,119-j*38},37,.4f+j*.073f,-.41f,j==1);
            }
            horn({{89,-55},{135,-103},{203,-28},{211*rig.spread,-158*rig.height}},38,true);
            slab({63,-91},{118,-26},38,.57f,-.22f,true);
            slab({61,-49},{137,-78},32,.67f,-.31f);
            for(int j=0;j<11;j++){
                float x=71+29*rnd(),y=-16+j*6.f;
                lock({{x,y},{x+19,y+14},{x+7,y+35},{x+32-j*2,y+41+23*rnd()}},13,.27f+.21f*rnd());
            }
            for(int j=0;j<10;j++){
                float x=83+23*rnd(),y=26+j*6.f;
                lock({{x,y},{x+36,y+19},{x+22,y+44},{x+26-j*3,y+40+29*rnd()}},15,.27f+.29f*rnd());
            }
            slab({78,-25},{114,53},25,.67f,-.12f);
            slab({67,1},{84,72},20,.44f,-.27f,true);
        }
        chin();
        zoom.x=rig.scale;
        oval({f(.47f),f(.26f),f(.12f),1},{0,-21},94,96);
        for(float side:{-1.f,1.f}){
            zoom.x=side*rig.scale;
            eye();
            // Shelf of stone over the orbit, swept into the horn.
            slab({82,-58},{20,8},25,.69f,-.22f);
            pen(pitch,7,{17,8},{41,15},{74,-29},{103,-23});
            pen(f(.8f),2.5f,{19,8},{32,6},{64,-11},{93,-24});
            slab({38,-89},{85,-64},25,.54f,-.2f);
            slab({25,-66},{27,8},19,.45f,-.18f);
            pen(f(.12f),4,{25,10},{26,16},{30,22},{62,34});
            pen(f(.61f),3,{24,14},{31,28},{57,31},{69,33});
            pen(f(.64f),2,{31,11},{37,20},{63,26},{82,7});
            slab({32,-91},{74,-39},23,.7f,.17f,true);
            slab({39,-98},{17,-37},24,.64f,-.34f);
        }
        zoom.x=rig.scale;
        slab({0,-108},{0,1},36,.65f,-.1f);
        spar({-1,-30},{2,-102},17);
        muzzle();
    }
    void draw(){torso();head();}
};
