#pragma once
// A red waxcap on springy, branching roots. The gills, painted skin and
// luminous patches share the cap's frame, independent of the face and feet.
struct Mushroom: Creature {
    P chin{};
    P jawTip() const {return chin;}
    RGB ink=0x220e24, earth=0x582735, warm=0xa95b35, rind=0xd78949;
    RGB gold=0xffaf38, cream=0xffdda0, ivory=0xfff3bf;
    Paint wood{earth,RGB(0xc07642),RGB(0x4b2030),.95f,22};
    Paint stem{earth,cream,rind,.83f,24};
    Paint light()const{return Paint{coat.aura,ivory,gold,.36f}.surface(Ember);}
    void localFrame(P p={},float angle=0,float sx=1,float sy=1){
        pivot=origin=p;axis={cosf(angle),sinf(angle)};zoom={sx,sy};
    }
    void capFrame(){
        float fan=val(motion::Fan);
        localFrame(rig.head,val(motion::Roll)*.01745329252f,
                   rig.scale*rig.spread*(1-.16f*fan),rig.scale*rig.height*(1+.23f*fan));
    }
    // Rippled lip and upper profile in cap coordinates, from left to right.
    P lip(float u)const{
        float x=258*u;
        return {x,31-42*u*u-4*sinf(7*u)+7*sinf(12*u+.26f)+4*sinf(20*u)};
    }
    P dome(float u)const{
        float w=u+.17f*(1-u*u);
        return {258*u,lip(u).y-(1-u*u)*(184-57*u*u+6*sinf(7*w)+5*sinf(11*u))};
    }
    void gills(){
        capFrame();
        film.sweep({earth,ink,earth,.7f},92,[&](float t){
            float u=2*t-1;
            return std::pair{world(lip(u)-P{0,3}),world(P{258*u,98-109*u*u})};
        });
        int count=30+int(11*density);
        for(int i=1;i<count;++i){
            float a=(i/float(count)-.5f)*3.14159f;
            float u=sinf(a),h=fabsf(u);
            P p{62*u,21},end{255*u,98-109*u*u};
            P b{190*u,111-101*u*u};
            P gap{(2+17*(1-h))*(u>0?1.f:-1.f),10};
            shape({ink,f(.34f),gold,.7f,18},p,b-gap,lip(u)-gap*.3f,end,b+gap,lip(u)+gap);
            pen({earth,rind,gold},3,p,b-gap,lip(u)-gap*.3f,end);
        }
        localFrame();
    }
    void leaf(P root,P tip,P bow,float w){
        P d=(tip-root)*length,n=d.normal();
        tip=root+d;
        P m=root+d*.5f+bow;
        shape({RGB(0x193133),RGB(0x24694a),RGB(0x91ae51),1,18},root,
              m-n*w,m-n*w,tip,m+n*w,m+n*w);
        shape({RGB(0x364a36),RGB(0x78a845),RGB(0xb8d866),.7f,22},root,
              m-n*w,m-n*w,tip,m,m);
        pen(RGB(0xdddb6d),w*.11f,root,m,m,tip);
        pen(RGB(0xfdd776),w*.055f,root,m-n*w,m-n*w,tip);
        for(float t:{.35f,.57f}){
            P vein=Curve{root,m,m,tip}.at(t);
            pen(RGB(0x9cb746),w*.064f,vein,vein+d*.11f,vein+d*.13f+n*w*.4f,
                Curve{root,m+n*w,m+n*w,tip}.at(t+.15f));
        }
    }
    void lamp(P c,float r,float aspect,float slope){
        float h=r*aspect;
        auto wax=[&](Paint paint,float size,float y){
            film.sweep(paint,24,[&](float t){
                float a=(t-.5f)*3.14159265f;
                float d=cosf(a)*r*size;
                P m=c+P{.1f*r*sinf(a*2.5f),h*(y+sinf(a)*size)};
                return std::pair{world(m-P{d,d*slope}*(1+.06f*sinf(a*6))),
                                 world(m+P{d,d*slope}*(1-.08f*sinf(a*4)))};
            });
        };
        wax({f(.65f),f(.44f),f(.84f)},1.17f,.09f);
        wax({f(.27f),f(.83f),f(.63f),.72f},1.03f,0);
        wax(light(),.88f,-.13f);
        pen(ivory,r*.1f,c-P{r*.68f,h*.22f},c-P{r*.37f,h*.93f},
            c+P{r*.12f,-h*.76f},c+P{r*.49f,-h*.55f});
    }
    void cap(){
        capFrame();
        // The sloped outer veil transitions from a sunlit crown to a
        // deep underside. The last two bands roll over the gill edges.
        auto band=[&](float lo,float hi,Paint color){
            film.sweep(color,128,[&](float t){
                float u=2*t-1;
                P a=dome(u),b=lip(u);
                return std::pair{world(mix(a,b,lo)),world(mix(a,b,hi))};
            });
        };
        band(0,1,{f(.42f),f(.63f),f(.28f),.89f,13});
        band(.55f,1,{f(.3f),f(.52f),f(.23f),.77f,15});
        for(int i=0;i<int(44*density);i++){
            float u=1.85f*rnd()-.925f;
            P a=dome(u),b=lip(u);
            float k=.34f+.36f*rnd();
            P start=mix(a,b,k),end=mix(a,b,.93f);
            P bow{-56*u+6,8};
            pen(f(.37f+.14f*rnd()),.8f+4*rnd(),start,mix(start,end,.2f)+bow,mix(start,end,.8f),end);
        }
        film.sweep({f(.51f),f(.86f),f(.61f),.73f,14},76,[&](float t){
            P p=dome(t*1.07f-.93f);
            float d=t*(1-t)*80;
            return std::pair{world(p),world(p+P{0,d})};
        });
        pen(f(.89f),4,{-169,-65},{-134,-91},{-103,-112},{-76,-119});
        band(.9f,1,{f(.75f),f(.41f),f(.65f),1});
        for(int i=0;i<2;++i)
            film.sweep(i?Paint{rind,ivory,gold,.44f}:Paint{f(.46f),f(.32f),f(.22f),1},128,[&](float t){
                float u=2*t-1;
                P a=lip(u);float r=sqrtf(1-u*u);
                return std::pair{world(a-P{0,(i?1.f:11.f)*r}),world(a+P{0,(i?6.f:11.f)*r})};
            });
        lamp({-97,-79},35,.78f,-.22f);
        lamp({-176,-22},19,.77f,-.3f);
        lamp({22,-40},43,.92f,.12f);
        lamp({145,-28},29,.78f,.48f);
        lamp({67,-105},16,.65f,.36f);
        lamp({-47,-37},9,.96f,.2f);
        lamp({90,-14},11,.8f,.1f);
        lamp({-143,-48},7,.81f,-.32f);
        lamp({-14,-119},12,.67f,-.14f);
        pen(f(.32f),7,{75,-83},{92,-69},{103,-75},{127,-77});
        leaf({97,-78},{202,-88},{2,-19},18);
        leaf({97,-78},{136,-137},{-17,-10},23);
        localFrame();
    }
    void foot(P p,float side){
        P hip=rig.hip+P{41*side,4};
        stroke(wood,{hip,hip+P{46*side,3},p-P{19*side,20},p},33,39,38,27);
        localFrame(p,0,side,1);
        for(int i=2;i>=-1;--i){
            float k=i*25.f;
            P d{k+48,34-2.f*i-4*std::abs(i)};
            Curve c{{-15,-5},{k-3,-14},{k+7,46},d};
            stroke(ink,c,18,26,17,1);
            stroke({warm,rind,earth,1,16},c,15,24,15,0);
            pen(cream,4,c.a,c.b-P{0,11},c.c-P{0,5},d);
            pen(warm,3,c.a,c.b,c.c,d);
            stroke({warm,rind,earth,.82f},{c.at(.48f),{k,24},{k+10,39},{k+18,42}},4,7,5,0);
        }
        localFrame();
    }
    void hand(P p,float side){
        P start=mix(rig.shoulder,rig.hip,.54f)+P{68*side,0};
        P elbow=mix(start,p,.45f)+P{22*side,-29};
        stroke(wood,{start,elbow,elbow,p},26,37,26,22);
        pen(rind,5,start,elbow,elbow,p);
        localFrame(p,side*(.17f+val(motion::Fan)),side);
        oval(wood,{4,-3},25,28);
        for(int i=-1;i<=1;i++){
            float x=i*19.f;
            Curve c{{0,-6},{x+22,-24},{x+36,10+7.f*i},{x*1.35f+30,47-7.f*i}};
            stroke(ink,c,16,24,19,1);
            stroke({rind,warm,RGB(0x5e2928),1,12},c,14,20,16,0);
            pen(cream,3,c.a,c.b+P{9,0},c.c+P{9,0},c.d);
        }
        leaf({0,-5},{58,-46},{5,-17},22);
        leaf({-6,3},{7,-61},{13,-6},17);
        localFrame();
    }
    void body(){
        P q=rig.shoulder,h=rig.hip;
        float w=1-val(motion::Fan)*.27f;
        stroke(stem,{rig.head,q-P{0,33},q,h+P{0,27}},71,88,125*w,62*w);
        oval({warm,cream,RGB(0x93503e),.91f,20},h,123*w,63,6);
        stroke({earth,cream,rind,.74f,16},{rig.head,q-P{0,4},h,h+P{0,54}},64,112*w,151*w,31);
        for(float side:{-1.f,1.f}){
            for(int i=0;i<6;i++){
                float x=side*(90-7*i);
                P d=h+P{(102-i*9)*side*w,7+5.f*i};
                pen(i%2?Paint{rind,rind,warm}:stem,2.5f,q+P{x*.79f,29},q+P{x*.94f,41},
                    h+P{x*1.36f*w,6},d);
            }
            leaf(h+P{75*side,0},h+P{166*side,25},{3*side,-15},20);
            leaf(h+P{66*side,16},h+P{142*side,-20},{0,-16},20);
        }
    }
    void face(){
        localFrame(rig.shoulder,.007f*val(motion::Roll),1-.15f*val(motion::Fan),1+.23f*val(motion::Fan));
        for(float side:{-1.f,1.f}){
            auto a=[&](float x,float y){return P{x*side,y};};
            P c=a(51,-4);
            float open=1-.92f*val(motion::Blink);
            oval({warm,rind,cream,.74f},c,39,39,-7*side);
            oval(earth,c,35,34*open,-8*side);
            oval({ink,ink,RGB(0x772631),.6f},c,31,31*open,-6*side);
            oval({gold,f(.67f),gold,.6f},c+P{-4,open},19,23*open);
            oval(ink,c+P{-6,0},13,20*open);
            oval(ivory,c+P{-11,-9*open},7,7*open);
            oval(light(),c+P{7,11*open},3,3*open);
            shape(earth,a(9,-6),a(33,-20),a(60,-31-31*open),a(96,-24),a(30,-9),a(59,-9-44*open));
            pen(ink,5,a(11,-8),a(30,-9-12*open),a(74,-10-40*open),a(91,-23));
            pen(cream,3,a(25,14),a(45,41),a(77,29),a(86,6));
            pen(warm,3,a(68,29),a(76,36),a(86,26),a(91,24));
            oval(rind,a(53,38),6,4,-2*side);
            oval(rind,a(67,37),3,2.5f,-side);
            oval(rind,a(61,46),3.5f,2,-side);
        }
        float bite=val(motion::Jaw)*16;
        stroke(ink,{{-34,31},{-24,57+bite},{27,61+bite},{35,28}},1,10+bite,9+bite,1);
        chin=world({0,54+bite*1.5f});
        pen(f(.53f),6,{-16,51+bite},{-6,46+1.8f*bite},{9,48+1.8f*bite},{18,49+bite});
        for(float side:{-1.f,1.f})
            shape({rind,ivory,cream,.6f},{side*24,37},{side*23,48},{side*17,51},
                  {side*14,54},{side*12,39},{side*12,43});
        localFrame();
    }
    void draw(){
        gills();
        hand(rig.rearPaw,-1);
        hand(rig.hock,1);
        foot(rig.farPaw,-1);
        foot(rig.nearPaw,1);
        body();
        face();
        cap();
    }
};
