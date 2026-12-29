#pragma once
// A dewdrop with a leaf caught in its crest. The contact patch stays on the
// ground while the dome stretches. The mouth, crest and bubbles ride the dome.
struct Slime: Creature {
    P jawTip()const{return world({0,71+30*val(motion::Jaw)});}
    RGB ink=0x052442,white=0xf4ffff;
    void leaf(P base,P tip,float bend,float radius){
        Curve stem{base,base+P{0,-bend},tip+P{-31,38},tip};
        P v=(tip-base).normal()*radius;
        shape({RGB(0x16635a),RGB(0x56c43b),RGB(0xffe566),1},base,stem.b+v,stem.c+v,tip,stem.b-v,stem.c-v);
        shape({RGB(0x47ab54),RGB(0xa5ed47),RGB(0xf4ffa0)},base,stem.b-v,stem.c-v,tip,stem.b,stem.c);
        pen(RGB(0xfaff9e),4,base,stem.b,stem.c,tip);
        for(int j=1;j<4;j++){
            P a=stem.at(j*.19f);
            pen(RGB(0x287e42),2,a,a+v*.24f,a+v*.6f+P{12,-2},a+v*.74f+P{18,-4});
        }
    }
    void draw(){
        const float squash=val(motion::Reach),blink=1-.96f*val(motion::Blink),gape=val(motion::Jaw);
        origin=rig.head;
        zoom={rig.scale,1-squash*.77f};
        const P top={-16,-175};
        auto dome=[&](Paint p,float w,float h,float y){
            film.sweep(p,56,[&](float t){
                float a=(t-.5f)*3.14159265f,sy=sinf(a);
                float r=cosf(a)*w*(.98f+.24f*sy+.064f*sinf(sy*7.f-2.1f));
                P c{top.x*(1-t),y+h*sy};
                return std::pair{world(c-P{r,0}),world(c+P{r,0})};
            });
        };
        // Sway the leaves around the stalk while the body compresses.
        P flow=delta[motion::Tail];
        leaf(top+P{3,30},top+P{-105,-49}+flow*.72f,84,40);
        leaf(top+P{5,24},top+P{137,-77}+flow,102,48);
        dome(ink,228,172,-5);
        dome({f(1),f(.87f),f(.73f)},223,168,-5);
        dome({f(.76f),f(.55f),f(.25f),.91f},218,163,-8);
        dome({f(.68f),f(.47f),f(.11f),.82f},202,155,-10);
        shape({f(.8f),f(.67f),f(.9f)}, {-227,72},{-162,224},{165,208},{223,72},
              {-152,164},{166,178});
        shape({f(.39f),f(.65f),f(.39f)}, {-184,93},{-128,115},{138,128},{182,94},
              {-114,161},{148,162});
        for(float s:{-1.f,1.f}){
            zoom.x=s*rig.scale;
            // Round lobes near the floor; they lift with the pounce.
            P c{197,105+delta[motion::Near].y};
            oval(ink,c,61,47,8);
            oval({f(.76f),f(.36f),f(.8f),.62f},c,57,42,8);
            pen(f(1),9,c+P{-12,-21},c+P{7,-48},c+P{45,-21},c+P{46,4});
            for(int i=0;i<3;i++){
                P b{132+i*19.f,53-17.f*i-21*s+flow.x*.17f};
                float r=11-2*i;
                oval(f(.81f),b,r,r);
                oval(f(.44f),b+P{0,-1},r-2,r-2);
                oval(white,b-P{r*.28f,r*.45f},r*.26f,r*.23f);
            }
            P e{77,-4};
            oval(f(.73f),e+P{1,4},38,55*blink,9*blink);
            oval({f(0),ink,f(.07f)},e,36,55*blink,9*blink);
            oval({ink,f(.36f),coat.aura},e+P{0,18*blink},23,28*blink);
            oval(RGB(0x071631),e-P{2,4*blink},21,38*blink);
            oval(white,e+P{-10*s,-22*blink},11,13*blink);
            oval(white,e+P{10*s,15*blink},4.5f,5*blink);
            pen(ink,10,{30,-14},{59,-15},{85,-61*blink},{119,-54*blink});
            oval(RGB(0xf799a7),{120,47},19,8,-4);
        }
        zoom.x=rig.scale;
        shape(ink,{-44,34},{-22,46},{17,46},{44,34},{-13,84+54*gape},{22,86+54*gape});
        shape({RGB(0xff6090),RGB(0xff99ac),RGB(0xff6090)},{-19,57+19*gape},{-5,45+24*gape},{9,45+24*gape},{22,54+19*gape},{-6,70+40*gape},{10,70+40*gape});
        for(float s:{-1.f,1.f}){
            zoom.x=s*rig.scale;
            shape(white,{18,42},{24,42},{30,40},{33,40},{25,63},{27,58});
        }
        zoom.x=rig.scale;
        shape({f(.75f),white,f(.8f)}, {-180,-35},{-137,-165},{-35,-181},{46,-145},
              {-102,-121},{-62,-101});
        oval(white,{-117,-96},37,11,-22);
        oval(white,{-163,-48},10,15,3);
        pen(f(.85f),13,{32,-140},{88,-131},{130,-95},{142,-51});
        oval(white,{114,-89},11,7,7);
    }
};
