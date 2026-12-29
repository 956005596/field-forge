#pragma once
// Oathbound revenant. The grip drives a foreshortened greatsword, separately
// from the skull, open gauntlet, layered cuirass and trailing cloth.
struct Wraith: Creature {
    P chin{};
    P jawTip()const{return chin;}
    RGB ink=0x070717, brass=0xc68643, gold=0xffdf94, pearl=0xfff5cd, bone=0xc9b394;
    Paint ghost()const{return Paint(coat.aura).surface(Ember);}
    Paint trim()const{return Paint{brass,gold,RGB(0x885339),.38f}.surface(Polished);}
    Paint steel(float k)const{return Paint{f(k+.23f),f(k),f(k-.27f),.9f,27}.surface(Polished);}
    void localFrame(P base,float a=0,float x=1,float y=1){
        origin=pivot=base;axis={cosf(a),sinf(a)};zoom={x,y};
    }
    // Fluted blades with exposed bevels, also used for the helmet and shoulders.
    void spire(P p,P q,float width,float arc,float light){
        P v=q-p,n=v.normal();
        auto at=[&](float t,float d){return p+v*t+n*d;};
        P l=at(.25f,arc-width*1.42f),r=at(.23f,arc+width*1.35f);
        P l2=at(.64f,arc-width*.21f),r2=at(.72f,arc+width*.33f);
        shape(steel(light),p,l,l2,q,r,r2);
        shape(steel(light+.23f),p,l,l2,q,at(.19f,arc-width*.3f),at(.73f,arc));
        pen(trim(),width*.116f,p,l,l2,q);
        pen(f(.87f),width*.07f,p,at(.16f,arc-width*.3f),at(.76f,arc),q);
        pen(ink,width*.12f,p,r,r2,q);
    }
    void relic(P c,float w,float h){
        P a=c-P{0,h},b=c+P{0,h};
        for(float s:{-1.f,1.f}){
            P u=c+P{w*s,-h*.11f};
            shape(steel(.5f),a,u,u,b,c,c);
            pen(trim(),.24f*w,a,u,u,b);
        }
        shape(Paint{coat.aura,RGB(0xd7fff5),coat.aura}.surface(Ember),
            a+P{0,h*.21f},c-P{w*.64f,0},c-P{w*.56f,0},b-P{0,h*.2f},
            c+P{w*.72f,0},c+P{w*.58f,0});
        pen(w>18?Paint(ink):ghost(),.22f*w,c-P{0,h*.57f},c,c,c+P{0,h*.54f});
    }
    void robes(){
        P s=rig.shoulder,h=rig.hip,drift=delta[motion::Tail];
        if(film.wear)film.wear->web=true;
        for(int j=0;j<17;++j){
            float z=(j-8)/8.f,t=fabsf(z),r=rnd();
            P a=s+P{100*z,-26+24*r},b=h+P{135*z,-42};
            P c=h+P{120*z+15,100-80*t}+drift*.38f;
            P d=h+P{213*z+35*(r-.5f),(150-64*t-48*r)*length}+drift*(.38f+.6f*r);
            float w=32-20*t+12*r;
            Curve folds{a,b,c,d};
            stroke({f(.23f),f(.025f),f(.28f),.78f,32*density},folds,w,1.65f*w,w*.37f,0);
            stroke({f(.46f),f(.17f),f(.48f),.74f},{a,b+P{w*.31f,0},c,d},w*.3f,w*.65f,w*.14f,0);
            pen(ink,3,a,b,c-P{w*.32f,0},d);
            pen(j%3==0?ghost():Paint(f(.5f)),j%3==0?1.8f:1.f,b,c-P{15,10},c,d);
        }
        for(float side:{-1.f,1.f}){
            auto L=[&](float x,float y){return s+P{x*side,y};};
            for(int j=0;j<4;j++){
                float t=j/4.f;
                P d=L(248-65*t,145+85*t)+drift*.58f;
                Curve c{L(68,5),L(175+41*t,20),L(125+46*t,166+47*t)+drift*.45f,d};
                stroke({f(.09f),f(.23f),f(.4f),.7f},c,22,35,11,0);
                pen(f(.52f),3,c.a,c.b,c.c,d);
                pen(f(.39f),1.7f,c.a,c.b+P{14*side,0},c.c+P{20*side,-18},d);
                pen(ghost(),1.2f,c.at(.4f),c.at(.54f)+P{12*side,10},c.c+P{8*side,-6},d);
            }
        }
        if(film.wear)film.wear->web=false;
    }
    void torso(){
        P s=rig.shoulder,h=rig.hip;
        stroke({f(.21f),f(.07f),f(.33f),1},{s-P{0,33},s,h,h+P{0,25}},96,139,59,49);
        for(float k:{-1.f,1.f}){
            auto at=[&](float d,float t){return mix(s,h,t)+P{d*k,0};};
            for(int i=3;i>=0;i--){
                float t=i*.194f+.23f;
                P a=at(97-i*9,t-.21f),d=at(-4,t+.36f);
                P b=at(92,t+.04f),c=at(29,t+.12f);
                shape(steel(.32f+.025f*i),a,b,c,d,at(64,t-.38f),at(15,t-.09f));
                pen(trim(),4,a,b,c,d);
                pen(f(.76f),1.4f,a,b,c,d-P{0,8});
                pen(ink,2,a,at(76,t-.16f),at(20,t-.07f),d);
            }
            for(int i=0;i<4;i++)
                spire(h+P{28*k,7},h+P{(39+i*22)*k,112.f-i*17},23,10*k,.32f+.04f*i);
            for(int i=0;i<3;i++){
                P a=s+P{9*k,42},b=s+P{(107-i*17)*k,-53.f+i*34};
                spire(a,b,29-i*3,-k*15,.38f-i*.03f);
                pen(trim(),3,b,b+P{-52*k,9},s+P{21*k,-6},a);
            }
            Curve chain{s+P{104*k,-35},s+P{104*k,16},s+P{58*k,46},s+P{17*k,12}};
            for(int i=0;i<14;i++){
                P a=chain.at(i/14.f),b=chain.at((i+1)/14.f),v=chain.normal(i/14.f)*(i%2?4.f:2.f);
                pen(trim(),2.1f,a,a+v,b+v,b);
                pen(brass,1.8f,a,a-v,b-v,b);
            }
        }
        relic(h,14,25);
        spire(s-P{0,32},s+P{0,96},24,0,.41f);
        relic(s+P{0,37},25,42);
    }
    void pauldron(P p,float side){
        localFrame(p,side*.07f,side);
        for(int i=0;i<4;i++){
            float x=i*16.f;
            spire({-31+x,10},{-23+x*2.3f,-100+i*13.f},21.f-i,16,.45f);
        }
        for(int i=2;i>=0;i--){
            float t=12.f*i;
            P a{-63,t},b{-32,-69+t},c{24,-64+t},d{96-t,35+t};
            oval(f(.16f),{2,t},59,37,12);
            shape(steel(.49f-.05f*i),a,b,c,d,{-16,10+t},{23,36+t});
            pen(trim(),4,a,{-18,15+t},{30,38+t},d);
            pen(f(.98f),2,a,b,c,d);
            pen(f(.23f),3,{-36,-8+t},{18,-40+t},{48,24+t},d);
        }
        spire({-39,9},{35,-71},27,6,.42f);
        spire({-29,19},{85,-19},19,-5,.34f);
        for(int i=0;i<3;++i){
            float t=i*11.f;
            P a{-55,3+t},d{36,21+t};
            shape(steel(.34f),a,{-37,27+t},{7,33+t},d,{-9,21+t},{26,18+t});
            pen(trim(),2.4f,a,{-37,27+t},{7,33+t},d);
        }
        for(int i=-4;i<=4;i++){
            P c{10.f*i,16.f-.19f*i*i-1.9f*i};
            oval(ink,c,3.8f,4);
            oval(trim(),c-P{.7f,.94f},2.4f,2.6f);
        }
        relic({-13,3},13,23);
        localFrame({});
    }
    void arm(P p,P elbow,P hand){
        Curve c{p,elbow,elbow,hand};
        stroke(f(.04f),c,36,48,40,19);
        stroke(steel(.28f),c,30,42,34,17);
        for(int j=0;j<5;++j){
            float t=j*.125f+.27f;
            P a=c.at(t),n=c.normal(t);
            P end=c.at(t+.2f);
            shape(steel(.41f),a,a+n*53,end+n*29,end,a-n*50,end-n*32);
            pen(trim(),2.7f,a+n*24,end+n*21,end-n*19,a-n*24);
        }
    }
    void talon(){
        localFrame(rig.farPaw,-.21f);
        oval(steel(.36f),{0,0},38,31,3);
        for(int i=0;i<5;i++){
            float x=(i-2)*15.f;
            P a{x,4},b{x*(1.45f+val(motion::Claw)*.54f)-9,15+11.f*sinf(i*.81f)};
            P c=b+P{-6,24.f-6*fabsf(i-2.f)};
            stroke(steel(.5f),{a,a,b,b},8,11,11,7);
            oval(steel(.68f),b,8,8);
            spire(b,c+P{12,8},10,9,.58f);
        }
        spire({-29,4},{8,-35},22,8,.34f);
        relic({-4,-9},11,16);
        localFrame({});
    }
    void skull(){
        localFrame(rig.head,val(motion::Roll)*.0174532925f,rig.scale,rig.scale);
        float open=val(motion::Jaw)*16;
        oval({f(.25f),ink,ink}, {0,-1},66,67);
        for(float side:{-1.f,1.f}){
            spire({side*45,11},{side*74,75},31,-9*side,.26f);
            spire({side*40,0},{side*76,30},18,-5*side,.51f);
            spire({side*52,-13},{side*85,-76},25,-8*side,.42f);
        }
        // Facial planes sit inside the helm. The ramus pivots at the temple
        // while the incisors and chin travel together with the jaw track.
        RGB umber=0x4d3332, dusk=0x291922, sand=0x996c55, light=0xe4c498;
        Paint ivory{light,pearl,sand,.83f,13};
        Paint ridge{sand,light,umber,.85f,11};
        Paint shade{dusk,RGB(0x926955),RGB(0x47353a),.77f};
        oval({ink,RGB(0x160f16),ink},{0,28+open*.5f},46,43+open*.5f);
        chin=world({0,71+open});
        for(float side:{-1.f,1.f}){
            auto a=[&](float x,float y){return P{x*side,y};};
            auto j=[&](float x,float y){return a(x,y+open);};
            shape(shade,a(44,13),a(48,37),j(43,58),j(9,69),a(23,34),j(38,40));
            stroke(ridge,{a(42,20),a(44,56),j(44,48),j(10,67)},5,4,8,6);
            shape(ridge,a(45,29),a(45,54),j(42,54),j(15,66),j(37,46),j(35,49));
            pen(pearl,1.8f,a(44,27),a(41,42),j(40,48),j(38,51));
            pen(umber,3,a(38,30),j(35,41),j(35,50),j(28,55));
            pen(bone,2.5f,a(44,25),a(44,39),j(43,54),j(27,60));
            shape(shade,j(32,49),j(25,48),j(12,43),j(-2,47),j(29,62),j(6,62));
        }
        stroke(ridge,{{-30,56+open},{-13,65+open},{13,65+open},{30,56+open}},3,12,12,3);
        shape(ivory,{-25,54+open},{-17,60+open},{16,58+open},{25,54+open},
            {-19,74+open},{17,74+open});
        pen(umber,1.7f,{-27,53+open},{-15,57+open},{14,57+open},{27,53+open});
        for(float side:{-1.f,1.f}){
            auto j=[&](float x,float y){return P{x*side,y+open};};
            shape(shade,j(39,47),j(38,55),j(23,62),j(11,70),j(32,58),j(22,57));
            shape(ridge,j(28,54),j(28,60),j(17,64),j(9,69),j(23,56),j(14,61));
            pen(umber,1.6f,j(24,59),j(24,62),j(10,66),j(9,69));
            pen(bone,2,j(23,58),j(23,59),j(12,64),j(11,67));
        }
        pen(umber,2,{-5,56+open},{-4,59+open},{-9,58+open},{-5,66+open});
        pen(umber,1.6f,{-6,61+open},{-9,64+open},{-11,63+open},{-11,68+open});
        pen(shade,3,{22,55+open},{12,63+open},{17,59+open},{7,65+open});
        // Cranium and maxilla, with the occlusion under the zygomatic arch
        // left dark instead of outlining the whole face.
        oval({dusk,bone,umber,.81f,16},{0,-18},54,47);
        oval({bone,light,umber,.78f},{0,18},29,24);
        for(float side:{-1.f,1.f}){
            auto a=[&](float x,float y){return P{x*side,y};};
            shape(ink,a(26,18),a(32,36),a(30,39),a(31,45),a(48,8),a(36,38));
            shape(shade,a(15,19),a(39,6),a(59,-13),a(57,14),a(29,47),a(30,18));
            shape(ridge,a(10,12),a(33,14),a(44,11),a(54,-6),a(33,36),a(57,28));
            stroke(ivory,{a(19,17),a(33,24),a(47,3),a(55,9)},3,4,11,3);
            pen(RGB(0xfde7bd),2,a(29,16),a(39,14),a(46,3),a(53,7));
            pen(umber,2.1f,a(26,24),a(42,18),a(45,23),a(49,17));
            shape(ridge,a(7,10),a(22,25),a(31,17),a(29,44),a(13,20),a(8,34));
            pen(ivory,4.5f,a(8,14),a(18,29),a(21,20),a(24,39));
            pen(umber,1.5f,a(26,26),a(24,29),a(30,31),a(27,38));
            // Recessed orbits, a cut lower lip, and an overhanging brow.
            oval(shade,a(26,0),22,19,-6*side);
            shape(ink,a(6,0),a(10,-4),a(39,-19),a(45,-8),a(11,31),a(50,7));
            oval({ink,RGB(0x103a3f),ink},a(24,3),12,9,-2*side);
            stroke({bone,light,RGB(0x65cdac),.67f},
                {a(10,7),a(17,24),a(41,9),a(44,-2)},1,3,2,0);
            stroke({sand,pearl,bone,.91f,11},{a(2,1),a(16,-5+side),a(37,-24+side),a(49,-8)},4,11,8,2);
            pen(umber,2.1f,a(2,3),a(20,1+side),a(33,-19+side),a(45,-9));
            pen(pearl,2.5f,a(2,-4),a(17,-8),a(29,-26),a(45,-13));
            pen(sand,2.2f,a(5,-4),a(16,-8),a(17,-13),a(18,-22));
            shape(ghost(),a(19,3),a(21,-2),a(25,2),a(30,-3),a(19,9),a(28,10));
            pen(ghost(),1.5f,a(21,3),a(23,1),a(26,0),a(27,-4));
            oval(Paint(RGB(0xf2fff2)).surface(Ember),a(24,3.25f),2.4f,3.22f,-side*.34f);
            pen(ghost(),1.f,a(25,4),a(29,3),a(29,-3),a(35,-4));
            pen(Paint(RGB(0x77d3ad)).surface(Ember),.91f,a(13,9),a(19,14),a(29,14),a(35,11));
            pen(umber,2,a(5,-10),a(11,-8),a(15,-9),a(19,-19));
            pen(dusk,1.55f,a(9,-7),a(23,-11),a(21,-21),a(24,-25));
        }
        // Asymmetric wear crosses the outer rim of the brow.
        pen(umber,2,{-40,-24},{-40,-16},{-34,-13},{-37,-11});
        pen(dusk,1.2f,{-37,-13},{-31,-12},{-34,-14},{-28,-9});
        pen(umber,1.35f,{-38,-16},{-38,-13},{-42,-12},{-43,-9});
        pen(dusk,1.8f,{35,12},{36,18},{41,15},{39,21});
        pen(umber,1.45f,{37,16},{36,19},{34,19},{34,23});
        // The nasal aperture is split only at the sill, preserving the bridge.
        stroke(ivory,{{0,-12},{0,1},{0,10},{0,19}},5,10,5,9);
        for(float side:{-1.f,1.f}){
            auto a=[&](float x,float y){return P{x*side,y};};
            pen(pearl,2.6f,a(2,3),a(7,9),a(15,25),a(13,30));
            stroke({sand,dusk,sand},{a(0,8),a(5,11),a(6,22),a(8,29)},1,4,9,3);
            shape(ink,a(0,9),a(2,6),a(7,17),a(10,27),a(-2,10),a(-7,29));
            oval(ink,a(6,24),5.6f,6.5f,side*-3);
            pen(dusk,2.4f,a(1,12),a(4,18),a(1,25),a(6,26));
            pen(pearl,1.8f,a(0,25),a(3,32),a(10,34),a(14,29));
        }
        shape(bone,{0,21},{1,26},{2,28},{4,30},{-1,26},{-2,29});
        pen(sand,1.3f,{-4,-12},{-6,-3},{-2,-2},{-4,8});
        pen(umber,1.5f,{7,-8},{6,-5},{6,1},{4,5});
        // Teeth follow a shallow arc with longer canines and shadowed molars.
        for(float side:{-1.f,1.f}){
            for(int i=4;i>=0;--i){
                float x=side*(3.2f+i*5.6f),y=43+.15f*i*i+.24f*side;
                float w=3.33f-.3f*i,tip=i==2?3.5f+side:(i==1?-1.f-.81f*side:0);
                Paint enamel{sand,i<3?pearl:sand,RGB(0x957052),.95f,7};
                P l{x-side, y+open+2.6f+.28f*tip},u{x+side*(i==2?2:0),y+tip};
                stroke(enamel,{l+P{side,11},l+P{side,4},l+P{0,3},l},w*.18f,w*1.04f,w,w*.69f);
                stroke(enamel,{u-P{side,12+tip},u-P{0,8},u-P{0,3},u},w*.37f,w*1.26f,w,i==2?.6f:w*.92f);
                pen(umber,1.35f,u-P{side*w,10},u-P{side*w,4},u-P{side*w,2},u);
            }
        }
        for(int i=-2;i<=2;i++){
            float k=float(i);
            P a{k*21,-23.f-fabsf(k)*5},b{k*37*rig.spread,-(126-20*fabsf(k))*rig.height};
            spire(a,b,23-2*fabsf(k),k*4,.46f);
            pen(trim(),2.8f,a,a+P{0,-28},b+P{-9*k,32},b);
            pen(ghost(),1.9f,a,a+P{k*4,-15},b+P{-9*k,42},b);
        }
        for(float side:{-1.f,1.f}){
            auto a=[&](float x,float y){return P{x*side,y};};
            shape(steel(.57f),{0,-13},a(20,-43),a(29,-36),a(67,-70),a(23,-18),a(47,-13));
            pen(trim(),5,{0,-11},a(26,-18),a(38,-13),a(67,-70));
            pen(gold,2,{0,-11},a(20,-43),a(29,-36),a(67,-70));
        }
        relic({0,-42},19,37);
        localFrame({});
    }
    void greatsword(){
        P move=delta[motion::Wing];
        localFrame(rig.nearPaw,(22+move.x)*.0174532925f,1,1-move.y/325);
        stroke(steel(.23f),{{0,68},{0,29},{0,-9},{0,-56}},11,12,12,10);
        for(float side:{-1.f,1.f}){
            auto a=[&](float x,float y){return P{x*side,y};};
            P tip={0,-303};
            shape(steel(.61f),{0,-39},a(57,-77),a(25,-230),tip,a(0,-125),a(0,-231));
            shape(steel(.33f),{0,-39},a(37,-84),a(16,-214),tip,a(-1,-134),a(-1,-230));
            pen(f(1),2.7f,{0,-39},a(57,-77),a(25,-230),tip);
            pen(ghost(),2.5f,{0,-39},a(37,-84),a(16,-214),tip);
            spire(a(21,-71),a(31,-165),13,-8*side,.32f);
            spire(a(12,-38),a(73,-106),24,side*15,.47f);
            spire(a(0,-46),a(85,-41),18,-15*side,.53f);
            pen(trim(),4,a(0,-18),a(30,-41),a(46,-26),a(73,-106));
        }
        pen(ghost(),2.3f,{0,-252},{0,-212},{0,-140},{0,-53});
        for(int i=0;i<4;i++){
            float t=-104-i*29.f;
            pen(ghost(),2.5f,{-9,t},{0,t+9},{3,t+10},{10,t-7});
        }
        relic({0,-58},21,39);relic({0,62},16,24);
        oval(f(.1f),{0,0},29,27);
        for(int i=0;i<4;i++){
            P a{-19,-16.f+i*11};
            stroke(steel(.55f),{a,a+P{14,-4},a+P{34,-5},a+P{40,-1}},6,8,8,4);
            pen(trim(),1.7f,a,a+P{6,-7},a+P{13,-3},a+P{13,5});
        }
        spire({18,20},{-4,-12},13,5,.45f);
        localFrame({});
    }
    void draw(){
        P s=rig.shoulder;
        robes();
        arm(s+P{-98,-12},s+P{-135,78},rig.farPaw);
        torso();
        arm(s+P{98,-12},rig.hock,rig.nearPaw);
        pauldron(s+P{-95,-8},-1);
        pauldron(s+P{104,-3},1);
        talon();
        skull();
        greatsword();
    }
};
