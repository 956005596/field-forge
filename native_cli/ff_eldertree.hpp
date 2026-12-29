#pragma once
// Old king of the grove. A heartwood face is framed by two living crowns:
// the canopy on the back and an antler-like diadem bound to the temples.
struct Eldertree: Creature {
    const RGB deep=0x102234,shade=0x0a4046,moss=0x23846b,mint=0x7ec872,sun=0xf9f9a1;
    const RGB jade=0x0d625a,pearl=0xecfff1;
    P jawTip()const{return world({0,68+val(motion::Jaw)*24});}
    RGB leaf(float l)const{
        float t=sat(l)*4;
        return t<1?mix(deep,shade,t):t<2?mix(shade,moss,t-1):t<3?mix(moss,mint,t-2):mix(mint,sun,t-3);
    }
    Paint fire(RGB c)const{return Paint(c).surface(Ember);}
    // Ridges and the ribbons between them follow the same curvature as the limb.
    void wood(Curve c,float r,float l,float end=0){
        float w=r*.88f;
        if(zoom.x>0)l*=.89f;
        stroke(f(.045f),c,w+1.8f,r*1.27f,r*.76f+2,end+1);
        stroke({f(l*.54f),f(l*.94f),f(l*.43f),.94f,27},c,w,r*1.19f,r*.75f,end);
        auto line=[&](float k,float width,RGB tone){
            P a=c.a+c.normal(0)*(k*w),b=c.b+c.normal(.32f)*(k*r*1.08f);
            P d=c.d+c.normal(1)*(end*k),e=c.c+c.normal(.7f)*(k*r*.6f);
            pen(tone,width,a,b,e,d);
        };
        line(-.67f,w*.18f,f(l+.22f));
        line(-.13f,w*.17f,f(l*.54f));
        line(.06f,w*.07f,f(l+.03f));
        line(.62f,w*.18f,f(l*.36f));
        if(r>=19){
            // A dark split in the bark with the light striking the exposed edge.
            P start=c.at(.11f),joint=c.at(.39f)+c.normal(.39f)*(-.31f*r);
            P corner=joint+c.normal(.41f)*(r*.21f),crack=c.at(.71f)+c.normal(.71f)*(-.43f*r);
            stroke(f(.09f),{start,c.at(.20f),joint,corner},0,w*.09f,w*.12f,w*.05f);
            stroke(f(.09f),{corner,corner,c.at(.6f),crack},w*.05f,w*.08f,w*.084f,0);
            pen(f(l+.23f),w*.05f,joint,corner,c.at(.53f),crack);
        }
    }
    void twist(Curve c,float w,float l){
        stroke(f(.075f),c,w*.1f,w*1.31f,w*1.29f,0);
        stroke({f(l-.1f),f(l),f(.18f),1,30*density},c,0,w*1.24f,w*1.1f,0);
        P b=c.b-c.normal(.3f)*w*.43f,e=c.c-c.normal(.7f)*w*.46f;
        pen({f(l+.06f),f(l+.22f),f(l)},w*.26f,c.a,b,e,c.d);
        pen(f(l*.48f),w*.19f,c.a,c.b+c.normal(.3f)*w*.25f,c.c,c.d);
        if(w>=13.f){
            P mid=c.at(.54f),n=c.normal(.54f)*w;
            const float h=.29f+.24f*rnd();
            P knot=c.at(h),kn=knot+c.normal(h)*(.12f*w);
            pen(f(l*.38f),w*.10f,c.a,c.at(h*.4f),knot,kn);
            pen(f(l*.48f),w*.11f,kn,mid+n*.56f,c.at(.78f)-n*.16f,c.d);
            pen(f(l+.21f),w*.062f,kn,mid+n*.7f,c.at(.78f),c.d);
        }
    }
    void blade(P p,P t,float r,float l){
        t=mix(p,t,.7f+.3f*length);
        P n=(t-p).normal()*r,b=mix(p,t,.3f),c=mix(p,t,.76f);
        shape({leaf(l-.2f),leaf(l),leaf(l+.04f),1},p,b-n,c-n*1.4f,t,b+n*1.28f,c+n*.65f);
        shape({leaf(l-.1f),leaf(l+.12f),leaf(l+.2f)},p,b-n,c-n*1.4f,t,b,c-n*.08f);
        pen(leaf(l+.3f),r*.08f,p,b,c-n*.08f,t);
    }
    // A branch in leaf, from the cool undersides out to the sunlit new growth.
    void spray(P c,float r,float l){
        oval({leaf(l),leaf(l-.16f),deep,.9f,14},c,r*.84f,r*.53f);
        for(int i=0;i<8;i++){
            float u=(i-3.5f)*.25f, h=.65f-.47f*fabsf(u);
            P p=c+P{u*.69f,-h*.47f}*r;
            blade(p,c+P{u+.13f,.63f-rnd()*.4f}*r,r*.205f,l-.24f+.13f*rnd());
        }
        for(int j=0;j<3;j++){
            for(int i=-2;i<=2;i++){
                float u=i*.32f+.12f*rnd(),h=.34f*u*u+j*.26f;
                float v=l+.16f*j+.09f*rnd()-.07f*fabsf(u);
                P tip=c+P{1.22f*u+.24f*sinf(i*1.92f+j),h-.65f-.16f*rnd()}*r;
                P root=c+P{u*.63f-.19f,h-.16f}*r;
                if(film.wear)film.wear->web=(j==0||abs(i)==2);
                blade(root,tip,r*(.174f+rnd()*.07f),v-.035f*j);
                if(film.wear)film.wear->web=false;
            }
        }
    }
    void bud(P p,float w){
        P top=p-P{0,w*1.45f},tip=p+P{0,w*1.45f};
        auto gem=[&](Paint paint,float size){
            shape(paint,mix(p,top,size),p+P{-1.42f*w,.18f*w}*size,p+P{-.78f*w,.66f*w}*size,
                  mix(p,tip,size),p+P{1.42f*w,.18f*w}*size,p+P{.78f*w,.66f*w}*size);
        };
        gem(f(.095f),1.35f);
        gem(Paint{f(1),f(.82f),f(.45f),.7f}.surface(Polished),1.23f);
        gem(jade,1);
        gem(Paint{pearl,coat.aura,jade,.7f}.surface(Ember),.81f);
        oval(fire(pearl),p-P{w*.16f,0},w*.17f,w*.43f);
    }
    void pendant(P p,float span,P wind){
        P tip=p+P{0,span}+wind;
        Curve c{p,p+P{8,span*.32f},tip-P{9,span*.4f},tip};
        stroke(shade,c,4,3,2,1);
        pen(leaf(.8f),1.3f,c.a,c.b,c.c,c.d);
        for(int j=0;j<4;j++){
            P a=c.at(.15f+.17f*j);
            blade(a,a+P{(j&1)?-10.f:10.f,16-j*1.7f},4,.48f+.31f*rnd());
        }
        bud(tip,7.2f);
    }
    void canopy(float side){
        origin=rig.shoulder;
        zoom={side*rig.spread,rig.height};
        P w=delta[motion::Wing],drift=delta[motion::Tail];
        w.y+=15;
        drift.x*=side;w.x*=side;
        // Two low boughs and a higher central fan.
        wood({{26,49},{234,-36},{89,-92},P{260,-158}+w},44,.38f);
        wood({{70,5},{173,-137},{42,-125},P{126,-194}+w*.7f},56,.53f);
        wood({{121,-106},{162,-141},{251,-127},P{211,-204}+w},25,.44f);
        wood({{171,-56},{250,-55},{214,-147},P{298,-127}+w},14,.57f);
        twist({{168,-54},{235,-84},{227,-135},P{257,-179}+w},9,.6f);
        for(int j=0;j<3;j++){
            P a{187+21.f*j,-94-j*9.f},b=a+P{8,74-j*13.f}+drift*.44f;
            stroke({moss,shade,deep,.7f},{a,a+P{9,32},b-P{12,16},b},4,2,3,0);
        }
        pendant(P{282,-124}+w,84,drift*.69f);

        for(int j=0;j<5;j++){
            float k=j*.25f;
            spray(P{244-212*k,-129-k*59+side*6}+w*(1-k*.58f),60+9*rnd(),.22f+rnd()*.06f);
        }
        spray(P{216,-161}+w,71,.38f);
        spray(P{139,-172}+w*.78f,65,.41f);
        spray(P{65,-184}+w*.4f,77,.43f);
        spray(P{173,-111}+w*.65f,46,.34f);
        spray(P{268,-111}+w,33,.34f);
        // Foreshorten the near edge of the canopy and pick out a few new leaves.
        for(float t:{0.f,.2f,.41f,.63f,.86f}){
            P a=P{88+157*t,-164+51*t+7*side}+w;
            for(int j=0;j<3;j++)blade(a,a+P{10+rnd()*30,-23+8.f*j},9,.61f+.08f*rnd());
        }
    }
    void trunk(float side){
        zoom={side,1};origin=rig.hip;
        P high=rig.shoulder-rig.hip;
        high.x*=side;
        P anchor=rig.rearPaw-rig.hip;
        anchor.x+=delta[motion::Hip].x*(1-side);
        // Roots stay planted when the chest drops into the two-handed slam.
        const float dy=delta[motion::Hip].y;
        wood({high+P{18,18},{79,-123},{-22,43},anchor+P{-96,2}},68,.46f,20);
        wood({high+P{82,40},{12,-60},{28,16},anchor+P{41,-5}},38,.43f);
        wood({{49,-46},{128,6},{69,86-dy},anchor+P{89,0}},29,.61f);
        wood({{14,-9},{111,40},{32,95-dy},anchor+P{-31,10}},34,.57f);
        wood({{19,-12},{49,45},{119,61},anchor+P{19,13}},17,.65f);
        wood({{17,8},{13,57},{34,75-dy},anchor+P{-128,13}},23,.44f);
        twist({{30,-15},{60,32},{4,45-dy},{50,79-dy}},11,.62f);
        twist({{62,-4},{51,71},{130,38},anchor+P{25,-7}},11,.44f);
        twist({{68,5},{90,26},{116,13},anchor+P{37,-15}},10,.56f);
        pen(fire(coat.aura),2,{22,31},{63,26},{28,61-dy},{103,72-dy});
        for(int i=0;i<5;i++){
            P a{float(i*6+76),57+float(i*2)};
            blade(a,a+P{8+24*rnd(),-30+21*rnd()},8,.27f+rnd()*.34f);
        }
    }
    void arm(float side){
        origin=rig.shoulder;
        zoom={side,1};
        P e=rig.hock-origin,hand=(side>0?rig.nearPaw:rig.farPaw)-origin;
        hand.x*=side;e.x-=delta[motion::Shoulder].x*(side-1);
        P base{85,23};
        wood({base,{149,-66},e-P{13,44},e},57,.43f,48);
        twist({{96,14},{156,36},e+P{5,-94},e+P{44,-59}},31,.58f);
        wood({e,{221,39},hand+P{22,-65},hand},47,.46f,46);
        twist({e+P{39,-11},e+P{-18,28},hand+P{31,-46},hand+P{17,15}},23,.57f);
        twist({{144,-28},{188,12},hand+P{-6,-68},hand+P{-25,0}},21,.67f);
        spray({146,-30},49,.4f);
        spray({119,-17},37,.44f);
        for(int j=0;j<4;j++)blade(P{145,12}+P{3,-8}*j,P{189,25}+P{11,-17}*j,12,.5f+j*.06f);
        twist({{158,-13},{215,23},e+P{6,-37},e+P{42,-70}},8,.75f);
        pen(fire(coat.aura),2,{167,-9},{201,4},e+P{4,-25},e+P{41,-68});
        pendant({145,-25},85,{delta[motion::Tail].x*.3f*side,delta[motion::Tail].y*.27f});
        // Layer the palm and the hooked, jointed roots over the forearm.
        origin=side>0?rig.nearPaw:rig.farPaw;
        const float size=1+val(motion::Claw);
        zoom={side*size,size};
        const float angle=side*sat(-hand.y*.011f)*-.49f;
        axis={cosf(angle),sinf(angle)};pivot=origin;
        oval(f(.05f),{3,1},54,51,-16);
        oval({f(.57f),f(.4f),f(.14f),.95f,32},{2,0},52,48,-16);
        for(int i=3;i>=0;--i){
            float x=-31+24.f*i,y=-6+4.f*i;
            float d=88-4.f*i-4*(i-1)*(i-1)-16*val(motion::Claw);
            P joint{x-17+i*12.f,y+33},tip{x-29+i*7.f,d};
            wood({{x*.63f,y-33},{x*.56f,y-12},joint-P{3,32},joint},16,.58f,14);
            oval({f(.69f),f(.52f),f(.28f),.87f,14},joint,15,19,-5);
            wood({joint,joint+P{-3,17},tip+P{21,3},tip},15,.61f);
            pen(f(.8f),2.2f,joint-P{10,8},joint-P{5,15},joint+P{2,-16},joint+P{13,-8});
        }
        wood({{-25,-17},{-79,-7},{-88,28},{-68,53}},21,.54f);
        twist({{-20,-32},{-54,-23},{-82,5},{-76,32}},12,.71f);
        for(int j=0;j<4;j++){
            P p{4+j*9.f,-24+j*2.f};
            blade(p,p+P{12+j*8.f,-36+j*10.f},11,.42f+rnd()*.25f);
        }
        for(float t:{-1.f,1.f}){
            P a{t*43,-19},d{t*16,16};
            twist({a,{t*35,28},{t*6,9},d},6,.71f);
        }
        bud({-1,-12},11);
        axis={1,0};
    }
    void beard(float side){
        zoom={side*rig.scale,rig.scale};
        float j=val(motion::Jaw),s=delta[motion::Tail].x*side;
        wood({{40,15},{107,56},{34,114},{25+s,158}},38,.43f);
        for(int i=0;i<6;i++){
            float x=77.f-12*i,a=48+5*i;
            P tip{x*.86f-11+s+15*rnd(),116.f+12*i+21*rnd()+j*7};
            P base{x,20.f+4*i+j*7};
            twist({base,{x+32,a},{x-42-s*.3f,a+53},tip},19,.36f+.105f*(i%3));
            twist({base,{x+1,a+22},{x-34,a+43},tip+P{-2,-12}},7,.63f);
        }
        twist({{42,63},{112,84},{45,145},{103+s,141}},15,.63f);
        twist({{74,38},{116,93},{78,109},{121+s,115}},12,.42f);
        // Mossy tendrils with a pale vein.
        for(int i=0;i<3;i++){
            float t=i*11.f;
            P a{76+t*.6f,18+t},d{119-t+s*.4f,109+t};
            P b{114+t,48+t*.3f},c{85.f-t,76+t};
            stroke({shade,leaf(.67f),jade,1},{a,b,c,d},2,7,3,0);
            pen(leaf(.88f),1.4f,a,b,c,d);
        }
    }
    void halfFace(float side){
        zoom={side*rig.scale,rig.scale};
        float j=val(motion::Jaw);
        // Trunk flutes curve around sunken temples and an irregular hairline.
        twist({{16,-50},{45,-134},{95,-115},{107,-79}},25,.52f);
        twist({{47,-77},{143,-130},{68,-36},{142,-67}},24,.46f);
        wood({{49,18},{133,-3},{60,-106},{133,-143}},24,.56f);
        wood({{90,-61},{151,-63},{110,-127},{186,-138}},14,.57f);
        twist({{98,-82},{125,-107},{159,-70},{169,-114}},8,.64f);
        for(int i=0;i<4;i++){
            float t=i/3.f;
            blade({108,-89},{98+t*49,-151+44*t},11,.51f+.11f*rnd());
        }
        for(int i=0;i<3;i++){
            float k=i*16.f;
            twist({{19+k,-51},{55+k,-73},{45+k,-133},{18+k,-144-k*.16f}},19,.52f+k*.004f);
        }
        for(int i=0;i<5;i++){
            float k=i*9.f;
            twist({{67,27},{119+k,-5},{127+k,-28},{131+k,-76+9.f*i}},13,.53f-.026f*i);
        }
        pen(fire(coat.aura),2.2f,{85,1},{115,-26},{98,-29},{138,-55});
        for(int i=0;i<7;i++){
            float t=i/6.f;
            P a{84,12-13*t},b{97+30*sinf(t*3.14f),-38+t*89};
            blade(a,b,13,.45f+.11f*rnd());
        }
        // Temple curls and cheek planes.
        shape({f(.19f),f(.51f),f(.25f),.96f,13},{72,-26},{95,18},{64,27},{38,66},{54,-1},{19,9});
        twist({{82,-33},{99,53},{41,9},{43,61}},16,.65f);
        twist({{87,-32},{119,52},{72,22},{84,81}},16,.55f);
        twist({{22,19},{45,30},{64,19},{84,6}},13,.64f);
        for(int i=0;i<3;i++){
            float t=i*5.f;
            pen(f(.11f),2.5f,{21,6+t},{41,22+t},{65,12+t},{74,-1+t});
            pen(f(.67f),1.8f,{24,9+t},{40,26+t},{66,13+t},{75,1+t});
        }
        // The incandescent iris dims to a slit during the blink.
        float lid=1-.98f*val(motion::Blink);
        shape(f(.05f),{9,9},{6,-14},{27,-38},{78,-21},{23,20},{67,10});
        auto eye=[&](float k,float h,Paint color){
            P a{39-25*k,-2+8*k},b{39+26*k,-2-8*k};
            shape(color,a,{32,-1-h},{42,-5-h},b,{29,3+h},{52,-3+h});
        };
        eye(1.13f,12*lid,{shade,jade,shade});
        eye(1,8*lid,Paint{jade,coat.aura,jade}.surface(Ember));
        eye(.75f,6*lid,fire(coat.aura));
        oval(fire(pearl),{38,-2},8,8.3f*lid,-1.5f);
        pen(fire(coat.aura),1.4f,{19,8},{51,18},{61,-8},{85,-10});
        // Frowned brow. The arch starts on the nasal bone and twists up past the ear.
        wood({{9,-10},{36,-39},{75,-20},{111,-68}},16,.72f);
        twist({{9,-12},{33,-48},{65,-23},{98,-57}},13,.89f);
        twist({{18,-23},{47,-48},{75,-47},{80,-76}},14,.69f);
        twist({{7,-10},{2,-29},{29,-38},{28,-70}},12,.61f);
        pen(f(.14f),2.8f,{4,-27},{14,-44},{29,-38},{43,-51});
        pen(f(.81f),1.5f,{6,-31},{14,-46},{29,-42},{43,-54});
        pen(f(.17f),2,{66,-5},{74,-5},{77,-10},{86,-11});
        // Upper lip fans out into two gnarled, winding oak moustaches.
        shape({f(.28f),f(.58f),f(.19f),1,20},{8,24},{50,25},{49,93},{103,51},{24,47},{42,111});
        twist({{5,31},{59,24},{43,103},{109,57}},17,.72f);
        twist({{1,38},{42,32},{41,97},{80,93}},12,.58f);
        twist({{16,31},{47,28},{58,72},{91,42}},10,.85f);
        pen(f(.82f),2,{18,43},{45,49},{48,107},{99,65});
        twist({{0,53+14*j},{46,86+15*j},{8,109+14*j},{35,151+8*j}},21,.59f);
        twist({{3,60+20*j},{45,110+6*j},{-1,113+16*j},{14,161+8*j}},9,.73f);
        // A flared nose wing, dark nostril and recessed fold.
        oval({f(.72f),f(.46f),f(.12f),1,14},{15,27},14,12,-3);
        oval(f(.04f),{17,31},8,4,-2);
        pen(f(.82f),2.5f,{11,24},{19,15},{28,22},{28,28});
        pen(f(.16f),3,{20,8},{27,14},{37,27},{34,33});
    }
    void face(){
        origin=pivot=rig.head;
        float a=val(motion::Roll)*.017453293f;
        axis={cosf(a),sinf(a)};
        zoom={rig.scale,rig.scale};
        oval({f(.32f),f(.12f),f(.07f),.94f,34},{0,18},99,119);
        for(float side:{-1.f,1.f})beard(side);
        zoom.x=rig.scale;
        oval({f(.56f),f(.33f),f(.14f),.97f,35},{0,-9},89,98);
        float j=val(motion::Jaw);
        oval(f(.025f),{0,47+8*j},38,13+11*j);
        shape({deep,jade,deep},{-26,48},{-9,40},{9,40},{26,48},{-7,50+29*j},{7,50+29*j});
        shape(Paint{jade,coat.aura,jade}.surface(Ember),{-22,49+12*j},{-10,45},{10,45},{22,49+12*j},
              {-7,51+15*j},{7,51+15*j});
        pen(f(.76f),5,{-26,60+11*j},{-17,55+16*j},{15,56+16*j},{26,60+11*j});
        for(float side:{-1.f,1.f})halfFace(side);
        twist({{0,61+24*j},{3,91+17*j},{-13,118+4*j},{4,139}},11,.48f);
        zoom.x=rig.scale;
        // A high, crooked nose bridge with a hooked tip.
        stroke({f(.21f),f(.68f),f(.54f),1,13},{{0,-27},{2,-7},{-3,18},{-1,29}},8,11,16,13);
        oval({f(.75f),f(.55f),f(.18f),.95f,11},{-1,27},14,14);
        pen(f(.89f),3.8f,{-7,-11},{0,3},{-14,23},{-6,32});
        pen(f(.33f),2.3f,{7,-6},{5,4},{13,18},{8,23});
        pen(f(.95f),2.7f,{-11,24},{-8,17},{5,16},{11,22});
        for(float side:{-1.f,1.f}){
            zoom.x=side*rig.scale;
            twist({{0,-40},{42,-78},{4,-66},{29,-119}},11,.66f);
            twist({{3,-48},{45,-99},{35,-70},{70,-94}},9,.79f);
            pen(fire(coat.aura),1.9f,{2,-48},{33,-70},{6,-93},{21,-108});
        }
        zoom.x=rig.scale;
        bud({0,-77},15);
    }
    void draw(){
        for(float s:{-1.f,1.f})canopy(s);
        for(float s:{-1.f,1.f})trunk(s);
        for(float s:{-1.f,1.f})arm(s);
        face();
    }
};
