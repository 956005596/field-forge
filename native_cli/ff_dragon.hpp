// Winged quadruped. All coordinates are rest-space joints or bone-local offsets.
// Each frame rebuilds the skin from the posed joints, including the webs and scales.
#pragma once
struct Dragon: Creature {
    RGB membrane,metal;
    float span,depth;
    P wrist{},tailTip{},chin{};
    void pose(const motion::Pose& p){
        // Keep the distant rear leg planted as the hips shift over it.
        backFoot=rig.hip+P{-62,112};
        Creature::pose(p);
    }
    const RGB ivory=0xfff4ca;
    P jawTip()const{return chin;}
    RGB gold(float v)const{
        return v<.64f?mix(RGB(0x472038),metal,sat(v/.64f)):mix(metal,ivory,sat((v-.64f)/.36f));
    }
    // Tapered fluted keratin with a narrow ridge and a warm backlit edge.
    void horn(Curve c,float r,float light=1.f,bool rings=false){
        auto rail=[&](float t,float h){
            float width=(1-t)*(1-.33f*t)*r;
            return c.at(t)+c.normal(t)*(width*h);
        };
        stroke(f(0),c,r+1,r*.67f+1,r*.21f+1,0);
        auto facet=[&](Paint m,float a,float b){
            film.sweep(m.surface(Polished,.9f*a,.9f*b),16,[&](float t){return std::pair{world(rail(t,a)),world(rail(t,b))};});
        };
        facet({gold(.06f),gold(.32f*light),gold(.8f*light)},-1,.18f);
        facet({gold(.27f*light),gold(.66f*light),gold(light)},.18f,1);
        facet({gold(.61f*light),gold(light),gold(.98f*light)},.14f,.32f);
        if(rings)for(float t=.12f;t<.57f;t+=.115f){
            pen(gold(.1f),1.35f,rail(t,-.94f),rail(t+.045f,-.1f),rail(t+.03f,.35f),rail(t-.018f,1));
            pen(gold(.98f*light),.87f,rail(t+.024f,-.3f),rail(t+.069f,.1f),rail(t+.051f,.44f),rail(t,.98f));
        }
    }
    void spike(P a,P b,float r,float light=1){
        P v=(b-a).normal()*r;
        horn({a,mix(a,b,.4f)-v*.57f,mix(a,b,.7f)-v*.32f,b},r,light);
    }
    // Overlapping teardrop scutes. Long axis follows the tangent of a spine.
    void plate(P a,P tip,float r,float v,float edge=0){
        P d=tip-a,s=d.normal()*r;
        auto along=[&](float t,float h){return a+d*t+s*h;};
        auto al=along(.04f,-1.38f),ar=along(.04f,1.38f);
        auto bl=along(.66f,-.81f),br=along(.66f,.81f);
        shape({f(v-.17f),f(v+.025f),f(.04f),.58f},a,al,bl,tip,ar,br);
        shape(Paint{f(v-.03f),f(v+.21f),f(v+.03f)}.surface(Polished,-.9f,-.32f),a,al,bl,tip,along(.22f,-.58f),along(.65f,-.31f));
        pen(Paint(mix(f(v+.28f),metal,edge)).surface(Polished,-.84f,-.39f),.14f*r,along(.07f,-.5f),along(.21f,-1.16f),along(.64f,-.53f),tip);
        pen(f(.02f),.11f*r,a,ar,br,tip);
        if(r>12){
            // Broken specular line and a darker bevel. The pattern stays
            // attached to each scale as its length changes.
            pen(mix(f(v+.16f),gold(.5f),edge*.32f),r*.069f,along(.09f,-.27f),
                along(.23f,.09f),along(.55f,.08f),along(.84f,-.04f));
            pen(f(.1f),r*.11f,along(.08f,.22f),along(.19f,.84f),along(.48f,.63f),along(.88f,.07f));
            pen(mix(f(v+.26f),ivory,.39f*edge),r*.047f,
                along(.17f,-.68f),along(.28f,-.79f),along(.46f,-.63f),along(.65f,-.39f));
        }
    }
    void scales(Curve c,int count,float w,float v,float sign=1){
        int n=int(count*density+.5f);
        for(int i=n-1;i>=0;i--){
            float t=(i+.32f)/n;
            P normal=c.normal(t),p=c.at(t)+normal*((rnd()-.5f)*w*.32f);
            float len=length*w*(1.83f+.55f*rnd());
            P tangent=normal.normal()*(-sign);
            plate(p-tangent*(len*.48f),p+tangent*(len*.52f)+normal*(w*.33f),w*(.8f+rnd()*.25f),v+.09f*rnd());
        }
    }
    void wing(bool front){
        float side=front?1.f:-1.f,k=front?1.f:.72f;
        float fan=val(motion::Fan);
        const P root=rig.shoulder+(front?P{45,-29}:P{-2,-31});
        auto project=[&](float x,float y){return P{side*x,y}*k;};
        P elbow=root+project(-24+fan*38,-65)+delta[motion::Wing]*.29f;
        P joint=root+project(73+delta[motion::Wing].x,-194+delta[motion::Wing].y);
        if(!front){
            joint=joint+P{-46,-47}-delta[motion::Shoulder]*.67f+delta[motion::Wing]*.42f;
        }
        if(front)wrist=joint;
        P hand=joint+project(6,4);
        auto finger=[&](float x,float y,float bend,float sag){
            P v=project(x*span*(1+fan),depth*(y+fan*(90-x))),end=hand+v;
            return Curve{hand,hand+v*.31f+project(bend,sag),hand+v*.72f+project(.8f*bend,sag),end};
        };
        Curve ribs[]={finger(191,166,14,-81),finger(137,165,15,-53),
                      finger(87,180,18,-36),finger(21,202,23,-10),
                      {hand,mix(hand,root,.35f),root+project(56,-68),root+project(45,19)}};
        auto web=membrane*(front?1.f:.58f);
        Curve arm{elbow,elbow+project(10,-51),joint+project(-56,5),joint};
        // The innermost web is bound to both upper and lower wing bones.
        auto inner=[&](float t){
            return t<.62f ? arm.at(1-t/.62f):mix(elbow,root,(t-.62f)/.38f);
        };
        if(film.wear)film.wear->web=true;
        film.sweep(Paint{f(.07f),web*.47f,f(.11f),.9f}.surface(Web),48,[&](float t){
            return std::pair{world(inner(t)),world(ribs[4].at(t))};});
        for(int j=0;j<4;j++)
            pen(web*.66f,1,hand,arm.at(.64f),mix(elbow,ribs[4].c,.24f*j),root+project(7.f*j,5));
        for(int i=0;i<4;i++){
            auto a=ribs[i],b=ribs[i+1];
            // Curve the free edge up between two stretched fingers. Each radial
            // strip has its own lighting, following the bones through a wing beat.
            auto skin=[&](float u,float t){
                float arch=4*u*(1-u);
                float lift=(.21f+.12f*(1-u))*arch;
                P p=mix(a.at(t),b.at(t),u);
                return p+(hand-p)*(lift*t*t)+project(3,7)*((1-t)*t*arch);
            };
            for(int j=0;j<24;++j){
                float u=(j+.5f)/24,bias=sinf(3.14159f*u);
                RGB color=web*(.49f+.66f*bias-.055f*i);
                Paint m{mix(f(.08f),color,.18f),color*.95f,mix(color,metal,.52f*bias)};
                // Bind the normal across the entire finger bay, not each color strip.
                auto slope=[](int j){return .62f*(j/12.f-1);};
                film.sweep(m.surface(Web,slope(j),slope(j+1)),26,[&](float t){return std::pair{world(skin(j/24.f,t)),world(skin((j+1)/24.f,t))};});
            }
            for(int j=1;j<9;++j){
                float u=j*.11f;
                auto at=[&](float t){return skin(u,t);};
                pen(j%2?web*.57f:web*1.1f,.64f,at(.14f),at(.43f),at(.71f),at(.96f));
                if(j==1||j==7){
                    P q=skin(.5f,.88f);
                    pen(web*.6f,1.1f,at(.16f),at(.67f),mix(at(.73f),q,.36f),q);
                }
            }
            for(int j=0;j<16;++j){
                P a0=skin(j/16.f,1),b0=skin((j+1)/16.f,1);
                stroke(gold(front?.75f:.42f),{a0,a0,b0,b0},1,1,1,1);
            }
        }
        if(film.wear)film.wear->web=false;
        for(int i=3;i>=0;i--){
            Curve c=ribs[i];
            float r=i==0?12:6;
            stroke(f(.02f),c,r,r*.71f,3,1);
            stroke({f(.32f),f(front?.48f:.31f),f(.07f),.55f},c,r*.78f,r*.46f,2,0);
            pen(gold(front?.78f:.47f),1.6f,c.a,c.b,c.c,c.d);
            horn({c.at(.87f),c.at(.95f),c.d,c.d+(c.d-c.c)*.27f},i?3.f:4.2f,k);
            if(i==0){
                for(int j=0;j<4;++j){
                    P a=c.at(.09f+.115f*j);
                    plate(a+project(-6,8),a+project(40,-4+4*j),12-j,.32f*k,.56f);
                }
            }
        }
        stroke({f(.1f),f(.4f),f(.12f),.8f},{root,root+project(46,-16),elbow+project(9,30),elbow},30*k,27*k,15*k,20*k);
        oval(f(.26f),elbow,20*k,22*k);
        spike(elbow,elbow+project(-10,-54),9*k,k);
        pen(f(.55f),3,root,root+project(46,-16),elbow+project(9,30),elbow);
        for(int j=2;j>=0;--j){
            P a=mix(elbow,root,.31f*j);
            plate(a+project(23,16),a+project(-14,-21),19*k,.28f*k,.57f);
        }
        stroke(f(0),arm,21*k,19*k,18*k,12*k);
        stroke({f(.2f),f(.48f),f(.28f),1},arm,19*k,16*k,16*k,11*k);
        scales(arm,8,10*k,.26f*k);
        for(int i=0;i<5;i++){
            float t=(i+1)*.16f;
            P p=arm.at(t),out=arm.normal(t)*(-side);
            plate(p+project(-3,15),p+out*(32-3*i)*k+project(28,0),16*k,.33f*k,.78f);
        }
        oval(f(.23f),hand,17*k,13*k);
        spike(hand+project(-8,-3),hand+project(30,-37),10*k,k);
        spike(hand+project(6,3),hand+project(47,-14),6*k,k);
        plate(hand+project(-14,11),hand+project(15,-11),15*k,.43f*k,.85f);
    }
    void tail(){
        auto root=rig.hip;
        P end=root+P{162,16}+delta[motion::Tail]*.55f;
        P curl=root+P{104,101}+delta[motion::Tail]*.19f;
        Curve c[2]={{root,root+P{98,19},curl-P{42,-4},curl},
                    {curl,curl+P{42,-4},end+P{29,46},end}};
        stroke({f(.21f),f(.45f),f(.31f),1},c[0],42,39,25,18);
        stroke({f(.31f),f(.51f),f(.22f),1},c[1],18,14,9,6);
        for(int i=18;i>=1;i--){
            int j=i>10;
            float t=j?(i-10)/9.f:i/10.f;
            P v=c[j].normal(t),p=c[j].at(t);
            float r=j?18-t*12:43-25*t;
            P out=p-v*(.72f*r);
            spike(out,out-v*(.8f*r+7)-v.normal()*r*.4f,.28f*r,.86f);
            plate(p+v.normal()*r*.47f,p-v.normal()*r*.9f-v*r*.46f,.77f*r,.34f,.56f);
            plate(p+v.normal()*r*.64f+v*.49f*r,p-v.normal()*r*.77f+v*r*.43f,.55f*r,.23f);
        }
        P n=c[1].normal(1),d=n.normal()*-1;
        tailTip=end+d*59;
        for(float side:{-1.f,1.f}){
            spike(end-d*16+n*(6*side),end+d*32+n*(23*side),7);
        }
        plate(end-d*15,tailTip,18,.38f,1);
        pen(Paint(coat.aura).surface(Ember),4,end-d*7,end+n*5,end+d*42,tailTip);
        pen(ivory,1.5f,end,end+n*4,end+d*32,tailTip);
    }
    void foot(P foot,float size,float lit,float spread=0){
        auto pt=[&](float x,float y){return foot+P{x,y}*size;};
        oval({f(.34f*lit),f(.17f*lit),f(0)},foot,38*size,22*size);
        for(int j=-1;j<=1;j++){
            float dx=j*17*(1+spread);
            float dy=j==0?0:-4;
            P base=pt(dx+5,dy-7),knuckle=pt(dx-7,dy+5);
            oval({f(.54f*lit),f(.25f*lit),f(.05f)},knuckle,15*size,17*size,-3*size);
            plate(base+P{8,-5}*size,knuckle+P{-11,5}*size,13*size,.35f*lit);
            P nail=knuckle+P{-6,4}*size;
            horn({nail,nail+P{-14,-2}*size,nail+P{-21,7}*size,nail+P{-24-8*spread,20}*size},8*size,lit);
        }
    }
    void leg(P root,P joint,P footPos,bool hind,bool nearSide){
        float k=nearSide?1:.72f;
        P muscle=mix(root,joint,.28f);
        P knee=hind?root+(nearSide?P{-28,63}:P{-42,33}):joint;
        Curve thigh{root,root+P{hind?-62.f:25.f,12},knee+P{hind?-10.f:18.f,-14},knee};
        if(hind){
            stroke({f(.18f),f(.3f*k),f(.04f),1},{knee,knee+P{23,13},joint+P{-17,-2},joint},21*k,35*k,17*k,14*k);
            oval(f(.17f),joint,19*k,15*k);
            scales({knee,knee+P{23,10},joint+P{-15,0},joint},6,15*k,.22f*k);
        }
        stroke({f(.15f),f(.33f*k),f(.19f*k),.85f},thigh,41*k,67*k,32*k,25*k);
        oval({f(.42f*k),f(.26f*k),f(.07f),.76f},root,48*k,42*k,-16);
        oval({f(.42f*k),f(.21f*k),f(.09f)},knee,27*k,24*k);
        Curve bone{joint,mix(joint,footPos,.36f)+P{-14,0},footPos+P{6,-23},footPos};
        stroke(f(0),bone,18*k,28*k,16*k,21*k);
        stroke({f(.38f*k),f(.28f*k),f(.14f),.65f},bone,16*k,27*k,13*k,19*k);
        oval(f(.27f*k),joint,18*k,17*k);
        scales(bone,6,11*k,.29f*k);
        for(int j=3;j>=0;--j){
            P a=bone.at((j+.4f)*.19f);
            plate(a+P{-16,-12}*k,a+P{26-j*1.f,-14+5.f*j}*k,21*k,.29f*k,.65f);
        }
        for(int j=0;j<4;j++){
            P a=bone.at(.14f+j*.16f);
            plate(a+P{-14,5}*k,a+P{3,-18}*k,10*k,.36f*k,.33f);
        }
        spike(joint+P{9,0},joint+P{46,-36}*k,10*k,k);
        if(nearSide){
            scales(thigh,5,15,.27f);
            for(int i=3;i>=0;--i){
                P a=thigh.at(i*.22f);
                plate(a+P{-34,-5},a+P{53.f-8*i,-40.f+i*12},33-i*3,.25f,.65f);
                plate(a+P{-38,-10},a+P{8.f,-34.f+i*13},21-i,.37f,.34f);
            }
            spike(muscle+P{16,-29},muscle+P{79,-73},9,.96f);
            plate(muscle+P{-28,-30},muscle+P{35,-70},26,.43f,.96f);
            scales({muscle+P{-37,-18},muscle+P{-46,-6},muscle+P{-42,6},muscle+P{-14,27}},5,8,.32f);
            pen(Paint(coat.aura).surface(Ember),3,muscle+P{-25,0},muscle+P{-5,-4},muscle+P{4,-25},muscle+P{31,-28});
        }
        foot(footPos,k*(hind?.92f:1.f),k,nearSide&&!hind?val(motion::Claw):0);
    }
    void torso(){
        P s=rig.shoulder,h=rig.hip;
        Curve spine{s+P{-8,-24},s+P{64,-59},h+P{-48,-53},h};
        for(int i=1;i<11;i++){
            P p=spine.at(i*.087f);
            spike(p,p+P{27.f,-35.f-i},11,.9f);
        }
        Curve line{s,s+P{74,6},h+P{-19,-7},h};
        stroke({f(.22f),f(.35f),f(.27f),.95f},line,81,94,47,47);
        oval({f(.36f),f(.22f),f(.08f),1},s,86,81,25);
        for(int i=-2;i<=2;i++){
            P v{0,i*18.f};
            scales({s+v,s+v+P{55,13},h+v+P{-50,-10},h+v},7,14,.35f-.045f*i);
        }
        // Two tangent-continuous neck arcs, scutes run to the skull and the
        // ventral bands contract on the inside of the bend.
        P base=s+P{16,14},n=rig.head+P{19,-6};
        P arch=mix(s,n,.55f)+P{24,-54}+delta[motion::Neck]*.66f;
        P handle=(n-base)*.13f;
        Curve neck[]={ {base,base+P{-81,6},arch-handle,arch},
                       {arch,arch+handle,n+P{54,-49}+delta[motion::Neck]*.32f,n} };
        auto at=[&](float t,float u){
            int j=t>=.5f;
            float k=sat(t*2-j),width=66-46*t+16*t*t;
            return neck[j].at(k)+neck[j].normal(k)*(width*u);
        };
        for(int j=1;j<8;j++){
            float t=j/13.f;
            P a=at(t,.66f);
            spike(a,a+P{46-18*t,-21-33*t},14*length,.94f);
        }
        for(int j=0;j<2;j++){
            float t=j*.5f;
            film.sweep({f(.16f),f(.4f),f(.24f),1},32,[&](float k){
                return std::pair{world(at(t+k*.5f,-1)),world(at(t+k*.5f,1))};});
        }
        for(int j=0;j<14;j++){
            float t=j/15.f;
            P a=at(t,-1),b=at(t,-.28f),v=at(t+.09f,-1),w=at(t+.09f,-.28f);
            shape({gold(.14f),gold(.55f),gold(.12f),.75f},v,mix(a,v,-.4f),a,b,v,w);
            pen(gold(.85f),1.4f,v,mix(a,v,-.4f),a,b);
            plate(at(t+.07f,-.36f),at(t,.38f),18-6*t,.32f,.19f);
            plate(at(t+.07f,.03f),at(t,.96f),25-12*t,.39f,.42f);
            plate(at(t+.06f,.5f),at(t,1.25f)+P{11,-11},16-5*t,.28f,.76f);
        }
    }
    void mouth(){
        float open=val(motion::Jaw),angle=-.65f*open;
        P pivot{-2,19};
        auto lower=[&](P a){
            P q=a-pivot;
            return pivot+P{q.x*cosf(angle)-q.y*sinf(angle),q.x*sinf(angle)+q.y*cosf(angle)};
        };
        chin=world(lower({-114,65}));
        // Gums, back of mouth, tongue, lower teeth, mandible.
        shape({RGB(0x19091a),RGB(0x1f091e),coat.aura}, {-112,39},{-47,4},{26,-1},{14,31},lower({-35,48}),lower({-26,68}));
        shape(Paint{RGB(0x50091d),coat.aura,metal}.surface(Ember), {-56,16},{-6,9},{-1,16},lower({-60,57}),{-42,32},lower({-34,43}));
        pen(gold(.88f),1.8f,{-43,20},{-13,24},lower({-25,42}),lower({-48,53}));
        shape({coat.aura,RGB(0xa91723),RGB(0x3a0b1e)},lower({-107,63}),lower({-96,33}),lower({-44,60}),{-16,30},lower({-88,76}),lower({-52,74}));
        pen(RGB(0xff9a6a),2,lower({-106,63}),lower({-76,38}),lower({-57,67}),{-16,31});
        for(int i=0;i<8;i++){
            P p{-109.f+i*10,62.f-2.45f*i};
            float h=i==1?21.f:8.f+3*(i%2);
            spike(lower(p),lower(p+P{3,-h}),i==1?5.f:3.6f,.92f);
        }
        P end=lower({-114,65});
        shape({f(.23f),f(.38f),f(.12f),.8f},end,lower({-92,85}),lower({-28,73}),{14,17},lower({-116,45}),lower({-69,68}));
        pen(gold(.83f),2.5f,end,lower({-99,58}),lower({-52,68}),{14,17});
        for(int j=0;j<5;j++){
            float x=-100+j*17;
            plate(lower({x,61-j*2.f}),lower({x+33,73-j*3.f}),9,.29f,.8f);
        }
        spike(lower({-73,67}),lower({-41,89}),7,.92f);
        spike(lower({-50,65}),lower({-8,88}),9);
        for(int i=0;i<10;i++){
            float x=-119.f+i*10;
            float y=39-1.7f*i-6*sinf(i*.7f);
            float len=i==2?30.f:i==7?18.f:11.f+(i%2)*4;
            horn({{x,y},{x-2,y+9},{x+1,y+len*.8f},{x+4,y+len}},i==2?6:4,.99f);
        }
    }
    void face(){
        auto crown=[&](float x,float y){return P{x*rig.spread,y*rig.height};};
        horn({{-36,-37},crown(-12,-91),crown(37,-78),crown(49,-128)},17,.8f,true);
        spike({-45,-25},crown(-10,-93),12,.87f);
        for(int i=0;i<4;i++){
            P a{30,8.f+i*5},b=crown(106-i*7.f,-43+i*32.f);
            plate(a,b,31-i*2,.37f,.97f);
            spike(mix(a,b,.57f),b,8,.85f);
        }
        oval({f(.52f),f(.24f),f(.06f),1},{1,-3},60,52,-11);
        mouth();
        // Swept muzzle with an upturned nose, serrated lip and a raised nasal ridge.
        shape({f(.12f),f(.47f),f(.24f),.85f},{-127,42},{-136,-7},{-51,28},{-7,-52},{-116,55},{-42,20});
        shape({f(.25f),f(.39f),f(.13f),.8f},{-120,40},{-87,8},{-57,-34},{6,-23},{-83,29},{-37,51});
        oval({f(.53f),f(.31f),f(.07f),1},{-111,28},18,16,-7);
        plate({-127,27},{-89,3},14,.39f,.86f);
        spike({-112,13},{-95,-19},8);
        spike({-84,4},{-64,-26},6,.91f);
        plate({-107,13},{-40,-22},13,.46f,.6f);
        plate({-94,24},{-28,-4},15,.43f,.45f);
        plate({-85,32},{-37,14},9,.35f,.18f);
        pen(gold(.64f),1.5f,{-126,42},{-82,15},{-57,48},{-17,14});
        pen(f(.02f),5,{-127,30},{-122,23},{-116,24},{-111,25});
        pen(Paint(coat.aura).surface(Ember),2.2f,{-124,32},{-121,27},{-116,25},{-111,25});
        pen(ivory,1.35f,{-127,25},{-119,18},{-112,21},{-107,24});
        horn({{9,-25},crown(46,-89),crown(91,-47),crown(150,-130)},21,1,true);
        horn({{29,-17},crown(55,-52),crown(91,-25),crown(108,-78)},12,.92f,true);
        plate({-37,-27},crown(54,-80),24,.46f,.89f);
        plate({-15,-28},crown(81,-59),28,.38f,.86f);
        // Layered cheek blades framing the orbit.
        plate({-17,3},{108,-35},30,.39f,.93f);
        plate({-27,16},{94,14},33,.32f,.74f);
        plate({-13,28},{77,53},23,.35f,.79f);
        plate({-14,33},{47,74},17,.31f,.64f);
        plate({-41,19},{39,1},18,.4f,.72f);
        plate({-33,24},{25,32},15,.26f,.56f);
        pen(Paint(coat.aura).surface(Ember),1.5f,{2,16},{24,20},{32,21},{58,18});
        pen(gold(.86f),2.1f,{6,7},{49,8},{76,-12},{94,-27});
        shape(f(0),{-65,1},{-54,-26},{-16,-35},{18,-30},{-44,21},{-17,15});
        float eye=1-val(motion::Blink);
        if(eye>.01f){
            P a{-54,-3},b{-10,-19};
            shape(Paint{metal,coat.aura,RGB(0xa51a18)}.surface(Ember),a,{-49,-7-7*eye},{-29,-9-14*eye},b,{-39,-3+20*eye},{-19,-8+8*eye});
            shape(Paint{ivory,RGB(0xffeb73),metal}.surface(Ember),a,{-48,-3-6*eye},{-32,-9-10*eye},b,{-39,-3+12*eye},{-28,-8+6*eye});
            oval(f(0),{-39,-6},1.95f,7*eye,-.2f);
            oval(ivory,{-44,-7},2.5f,2*eye);
        }
        for(int j=0;j<4;j++){
            P a{-83+10.f*j,19.f-j*4};
            plate(a,a+P{13,-6},4.6f,.4f,.42f);
        }
        for(int i=0;i<3;i++){
            P a{4+i*13.f,5-i*5.f};
            pen(gold(.59f),1.1f,a,a+P{2,-6},a+P{7,-9},a+P{12,-10});
        }
        // Brow breaks the silhouette above the eye, even at sprite scale.
        shape({f(.28f),f(.63f),f(.18f),.94f},{-74,0},{-44,-60},{-9,-34},{35,-66},{-50,-3},{-4,-11});
        pen(gold(.97f),2.8f,{-69,0},{-42,-9},{-14,-13},{27,-55});
        pen(gold(.91f),2,{-67,-10},{-44,-42},{-10,-33},{31,-62});
        plate({-42,-29},crown(21,-77),13,.52f,.97f);
        pen(Paint(coat.aura).surface(Ember),2.6f,{-29,3},{-8,-5},{-5,-21},{21,-24});
    }
    void draw(){
        wing(false);
        tail();
        P s=rig.shoulder;
        leg(rig.hip+P{-23,21},rig.hip+P{-21,72},backFoot,true,false);
        leg(s+P{-39,9},mix(s,rig.farPaw,.58f)+P{-6,-2},rig.farPaw,false,false);
        torso();
        wing(true);
        leg(rig.hip,rig.hock,rig.rearPaw,true,true);
        leg(s+P{3,15},mix(s,rig.nearPaw,.52f)+P{39,3},rig.nearPaw,false,true);
        origin=pivot=rig.head;
        zoom={rig.scale,rig.scale};
        float roll=val(motion::Roll)*.01745329252f;
        axis={cosf(roll),sinf(roll)};
        face();
    }
};
