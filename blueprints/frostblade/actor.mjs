import {canvas,ground,add,sub,mul,unit,mix,normal,hinge,dir} from './ink.mjs';

// A separate local frame for each thigh, greave, sleeve and blade.
function segment(ctx,a,b){
 const v=sub(b,a),d=Math.hypot(...v),axis=unit(v);
 return {...ctx.pen(a,[axis[1],-axis[0]],mul(v,1/30)),d}
}
// Round the outside of a bent limb with a single contour. Inside folds
// follow the bend without drawing a seam across the joint.
function cloth(ctx,start,bend,end,widths,color){
 const a=mix(start,bend,.72),b=mix(bend,end,.28);
 const curve=t=>mix(mix(a,bend,t),mix(bend,b,t),t);
 const path=[start,mix(start,bend,.32),mix(start,bend,.55),a,
  curve(.25),curve(.5),curve(.75),b,mix(bend,end,.48),mix(bend,end,.78),end];
 ctx.strip(color,path,widths,'k');
 return curve(.5)
}
function leg(ctx,start,toe,far){
 const ankle=add(toe,[-3,-6]);
 // The rear leg extends into the page, with less visible knee flexion.
 const joint=mix(mix(start,ankle,.51),hinge(start,ankle,34,35,-1),far?.94:.23);
 const dark=far?'d':'D',light=far?'n':'N';
 const knee=cloth(ctx,start,joint,ankle,[9,11,10,8,8,7,7,7,6,4,5],dark);
 const a=segment(ctx,start,knee),b=segment(ctx,knee,ankle);
 a.p('k',-7,4,-3,11,-5,14,3,22,-4,18,0,22,-6,23,-8,16);
 a.p(light,-2,5,6,7,7,13,5,20,3,14,-2,11,2,12);
 a.p('n',-5,18,3,20,5,17,4,22,0,24);
 a.p('d',-6,23,4,25,-3,26,1,29,-6,27);
 a.l(light,-3,23,4,24,6,22);
 b.p(light,2,-5,5,-3,5,2,1,5,-3,5,2,2);
 b.p('k',-5,-2,-1,2,-5,1,-4,5,2,7,-5,6);
 // Tall leather boots with the edge of the cuff below the kneecap.
 b.p('d',-6,6,1,8,6,5,4,15,3,24,4,30,-4,30,-4,19,-6,12);
 b.p('n',-5,8,1,10,5,7,3,15,1,22,-1,24,-2,16);
 b.p(light,0,11,5,7,2,15,1,20);
 b.l(far?'N':'b',3,10,1,16);
 b.l('g',-6,6,0,8,6,5);b.l('G',0,8,4,6);
 b.l('k',-4,21,1,24,3,22);b.l('n',-4,24,0,26,4,24);
 const {o,p,l}=ctx.pen(toe);
 o('d',-8,-6,1,-6,4,-4,10,-3,12,-1,12,0,0,0,-2,-1,-3,0,-9,0);
 p('n',-6,-6,0,-6,3,-4,8,-3,10,-2,-6,-2);
 p('k',-5,-5,-1,-4,2,-2,-3,-2);
 l('B',1,-5,6,-3,9,-3);l('g',-7,-7,-1,-6,1,-8);
}
function sleeve(ctx,sh,el,hand,back){
 const bend=cloth(ctx,sh,el,hand,[7,8,7,7,7,6,6,6,5,4,4],back?'d':'D');
 const a=segment(ctx,sh,bend),b=segment(ctx,bend,hand);
 a.p('d',-5,6,3,10,-4,13,3,20,-2,18,1,25,-4,27,-6,21);
 a.p('n',2,7,6,9,4,17,2,20);
 a.l('n',-5,19,2,23,-2,23);
 a.l('k',-4,25,1,27,4,25);
 b.p('n',-4,1,2,5,4,2,4,7,-2,6);
 b.p('d',-5,7,5,6,3,25,-3,26);
 b.p(back?'n':'N',-5,8,1,11,5,6,4,14,1,23,-3,17);
 b.p('D',-4,10,-1,12,1,21,-3,16);
 b.l(back?'N':'B',4,9,3,13,1,16);
 b.l('G',-5,7,0,10,5,6);b.l('y',0,10,3,8);
 b.l('g',-4,19,0,23,4,19);b.l('Y',0,22,3,20);
}
function glove(ctx,hand,ang){
 const {o,p,l}=ctx.pen(hand,dir(ang));
 o('D',-4,-3,2,-4,5,-2,4,3,-1,4,-4,2);
 p('b',-3,-2,1,-3,3,-2,2,0,-2,0);
 l('i',-3,-2,0,-3,2,-2);l('k',-1,1,-1,3);l('k',2,1,2,3);
 l('G',-4,0,-3,2);
}
function armor(ctx,hip,angle){
 const {p,o,l,dot}=ctx.pen(hip,dir(angle));
 // Long fitted indigo coat, open lapels, silk shirt and cross-body baldric.
 o('D',-12,4,-11,-9,-17,-23,-18,-35,-8,-44,4,-45,13,-39,17,-31,12,-17,9,-9,10,3,14,11,-4,14,-16,10);
 p('k',-12,-26,-4,-21,-4,-14,7,-9,-10,-11,-6,-8,-10,-7);
 p('n',-12,-37,-7,-40,1,-31,4,-16,-5,-24);
 p('N',-9,-38,-4,-39,1,-31,-3,-33,-4,-29);
 p('d',9,-33,16,-32,11,-16,6,-11);
 o('i',-5,-41,8,-42,13,-34,9,-24,5,-15,1,-27);
 p('b',-3,-39,5,-35,10,-38,8,-31,3,-28);
 p('I',3,-29,10,-33,6,-27,8,-28,5,-23);
 p('N',2,-26,7,-22,4,-17);
 o('t',-14,-37,-9,-45,0,-38,5,-15,-6,-26,-3,-28);
 p('T',-9,-42,-1,-37,3,-22,-3,-33);
 l('y',-10,-43,-1,-37,4,-19);l('G',9,-41,13,-34,7,-19);
 o('l',-13,-17,15,-33,15,-29,-11,-12);
 l('G',-11,-17,14,-31);l('y',4,-25,10,-28);
 o('G',1,-26,6,-29,9,-24,4,-21);p('d',3,-25,6,-27,7,-24,5,-23);dot('Y',6,-28);
 l('N',-10,-10,0,-9,7,-13);
 o('r',-13,-9,1,-7,11,-11,11,-4,5,0,-12,-1);
 p('R',-11,-8,4,-6,10,-9,4,-4,-9,-4);l('C',-7,-8,1,-7);
 o('l',-14,-4,8,-1,12,-4,12,0,6,4,-14,1);
 l('G',-13,-3,7,0,11,-2);l('g',-12,0,7,3);
 o('G',0,-4,7,-4,10,0,6,4,0,3,-2,0);
 p('y',-1,0,2,-3,7,-3,3,0);p('t',2,0,5,-2,7,0,4,2);dot('v',5,-1);
 for(const x of [-10,-6])l('y',x,-2,x,0);
}
function shoulder(ctx,a,angle){
 const {o,p,l,dot}=ctx.pen(a,dir(angle));
 for(let i=1;i>=0;i--){
  const y=i*5;
  o('N',-14,y+5,-10,y-5,0,y-9,9,y-5,11,y+3,4,y+1,-4,y+5,-10,y+5,-14,y+8);
  p('D',-13,y+5,-7,y-1,0,y-1,5,y,-4,y+4,-10,y+4);
  p('B',-11,y,-7,y-5,0,y-7,7,y-4,0,y-3,-6,y);
  l('i',-9,y-3,-5,y-6,0,y-7,6,y-5);
  l('G',-12,y+5,-5,y+3,2,y,9,y+1);
  l('Y',-6,y+3,-2,y+2);
 }
 o('G',-7,0,-2,-6,3,-2,-2,4);p('t',-5,0,-2,-4,1,-2,-2,2);l('U',-4,-1,-2,-3);dot('v',-2,-2);
}
function head(ctx,center,tilt,blink){
 const {p,o,l,dot}=ctx.pen(center,dir(tilt));
 o('S',-6,6,2,6,3,14,-3,17,-8,14);
 p('s',-5,7,1,9,2,13,-4,11);
 o('f',-9,-6,5,-10,11,-6,11,0,10,2,12,4,10,5,10,9,7,12,2,10,-5,6,-10,3);
 p('S',-6,-2,9,-4,10,1,6,0,4,3,3,6,0,7,5,11,-5,6);
 p('F',6,4,9,3,9,6,7,6,7,9,4,7);
 l('s',3,9,7,11,9,10);l('h',7,8,9,8);dot('w',11,4);
 l('h',3,-2,9,0);
 if(!blink){
  l('k',3,0,6,1,9,1);l('w',5,2,8,2);l('t',7,2,7,3);dot('U',8,3);dot('k',8,2);
 }else l('h',4,2,8,3);
 // White hair: long temple locks, blue half-tones under the fringe.
 o('B',-10,10,-13,5,-18,7,-14,1,-20,0,-15,-3,-19,-7,-13,-6,-17,-13,-9,-11,-10,-16,-5,-13,1,-18,1,-14,8,-14,13,-10,16,-4,12,-6,13,0,9,-4,5,1,6,-4,2,5,-1,8,0,3,-5,10,-5,6,-9,12);
 p('i',-17,-10,-9,-9,-10,-14,-5,-11,0,-16,0,-12,6,-13,12,-9,14,-6,8,-9,10,-6,5,-8,0,1,0,-4,-6,3,-4,-3,-13,1,-9,-4);
 p('I',-12,-10,-6,-9,-6,-12,-2,-11,0,-14,1,-11,7,-12,12,-9,6,-10,9,-6,5,-8,3,-3,2,-7,-3,-2,-1,-7,-9,-4,-5,-8);
 l('w',-7,-10,-4,-10,-2,-12);l('w',0,-10,3,-11,6,-11);l('w',4,-8,1,-4);
 l('N',-14,1,-9,0,-11,4,-6,1);l('b',-9,7,-6,2,-3,0);
 l('I',-15,-5,-11,-5);l('i',-12,4,-7,2);
 l('N',-3,7,1,1,2,-2);l('N',6,-4,8,-7);
 p('S',-5,5,-3,4,-2,7,-4,8);
 l('y',-4,7,-4,11);dot('Y',-4,8);l('U',-4,12,-4,14);
}
function fabric(ctx,a,wind,phase){
 // The two tails trail the hips on different arcs.
 const {o,p,l}=ctx.pen(a);
 const x=-32-wind*.62,y=45-wind*.32+phase;
 o('d',-11,-7,-25,11,x-12,y-12,x-18,y-4,x-9,y-6,x-12,y,x+1,y-6,x+10,y-4,-6,22,4,8,10,10,15,20,20,23,16,6,8,-4);
 p('t',-11,0,x-10,y-9,x-16,y-5,x-5,y-9,x-7,y-4,x+4,y-8,-9,12);
 p('T',-14,8,x-10,y-7,x+2,y-11);
 l('u',-18,10,x-8,y-8,x-15,y-5);l('G',-11,2,x-3,y-13,x-10,y-7);
 p('N',-9,4,-16,24,x+4,y-9,-15,17);
 p('n',-6,4,-9,15,x+7,y-5,-7,22);
 l('G',-8,23,x+9,y-5,x+4,y-6);
}
function sash(ctx,a,wind,phase,top){
 const {o,p,l}=ctx.pen(a);
 const x=top?-53-wind:-38-wind, y=(top?12:28)-wind*.6+phase;
 o('r',-2,-4,-14,-1,-30,y*.36-5,x+9,y-7,x,y-5,x+6,y-3,x-3,y+2,x+15,y-1,-15,6,0,3);
 p('R',-2,-3,-14,0,-30,y*.36-4,x+8,y-5,x+14,y-3,-15,4);
 l('c',-3,-3,-13,0,-30,y*.36-4,x+9,y-6);
 l('C',-15,0,-24,y*.26-2);
}
function weapon(ctx,hand,angle){
 const {o,p,l,dot,pos}=ctx.pen(hand,dir(angle));
 const end=85;
 o('d',-14,-2,10,-2,10,2,-14,2);
 for(let j=-11;j<9;j+=4)l('G',j,-1,j+2,1);
 o('G',-17,0,-13,-3,-11,0,-13,3);l('Y',-15,0,-13,-2);
 o('B',7,-4,end-23,-4,end,-8,end-9,-1,end-22,2,8,4);
 p('i',10,-2,end-22,-3,end-3,-7,end-10,-2,end-21,1,11,3);
 p('N',10,-3,10+.63*(end-10),-3,23,0,12,1);
 l('U',14,1,end-22,-2,end-5,-6);
 l('w',13,3,end-22,1,end-10,-2,end-2,-7);
 l('I',end-46,1,end-32,-2);l('v',end-40,-2,end-32,-3);
 o('g',3,-10,9,-6,12,-2,21,-1,13,2,8,6,4,11,5,3,3,1,6,-4);
 p('y',5,-8,11,-1,17,0,10,1,6,7,7,2,5,0,8,-2);
 l('Y',6,-5,10,-1,14,0);p('t',6,0,9,-2,12,0,9,2);dot('v',9,0);
 return pos(end,-8);
}
export function actor(pose){
 const ctx=canvas();
 const {x,y,lean,grip,angle,off,front,back,wind,wave,blink}=pose;
 const hip=[x,y],body=ctx.pen(hip,dir(lean));
 const headAt=body.pos(3,-57),sh=body.pos(-12,-35),far=body.pos(11,-35);
 const hand=add(sh,grip),other=add(far,off);
 const elbow=hinge(sh,hand,24,24,1),otherElbow=hinge(far,other,22,22,1);
 const tie=add(headAt,[-15,-1]);
 // Wind-swept silver ponytail and braided red binding.
 if(!pose.guard){
 const lock=ctx.pen(tie),tx=-28-wind*.38,ty=20-wind*.48+wave;
 lock.o('b',2,0,-7,-6,-15,-7,-23,-3,tx,ty-9,tx-9,ty-8,tx-3,ty-5,tx-11,ty,tx,ty-2,tx-3,ty+6,tx+9,ty-2,-10,6,-5,4,2,4);
 lock.p('i',-2,-1,-10,-5,-17,-4,-21,-1,tx,ty-8,tx-6,ty-7,tx+2,ty-5,-14,3,-7,1);
 lock.l('w',-7,-3,-13,-5,-18,-3,-22,1,tx,ty-9);
 lock.l('B',-5,2,-13,2,tx+3,ty-4,tx-6,ty);
 lock.l('N',-8,4,-14,6,tx+1,ty+1);
 lock.o('R',-5,-4,-1,-4,0,3,-4,5,-6,1);lock.l('Y',-5,-2,-4,3);
 }
 leg(ctx,body.pos(6,1),[front,ground-(pose.lift||0)],true);
 fabric(ctx,hip,wind,wave);
 leg(ctx,body.pos(-6,2),[back,ground],false);
 sleeve(ctx,far,otherElbow,other,true);glove(ctx,other,10);
 armor(ctx,hip,lean);
 // Let the coat overlap the trouser tops as the stance opens.
 const hem=ctx.pen(hip,dir(lean*.35));
 hem.o('D',-13,1,3,4,-2,15,-12,22,-26-wind*.4,26,-20,16);
 hem.p('n',-11,4,-2,6,-11,14,-21,21);
 hem.p('t',-10,15,-3,11,-12,21,-23,24);
 hem.l('G',1,6,-5,15,-14,21,-23,24);
 hem.l('u',-5,14,-13,19);
 sash(ctx,body.pos(-10,-4),wind,wave,false);
 const scarf=ctx.pen(body.pos(0,-42),dir(lean));
 sash(ctx,body.pos(-10,-41),wind,-wave,true);
 scarf.o('r',-14,-10,-5,-8,9,-7,13,-3,10,3,1,6,-13,2);
 scarf.p('R',-12,-7,0,-3,11,-4,8,0,1,3,-6,2);scarf.l('c',-11,-6,1,-2,10,-4);scarf.l('C',-1,-2,6,-3);
 if(pose.guard)pose.guard(ctx,headAt,lean);else head(ctx,headAt,lean*.46,blink);
 sleeve(ctx,sh,elbow,hand,false);shoulder(ctx,sh,Math.atan2(sh[0]-elbow[0],elbow[1]-sh[1])*27);
 const tip=pose.guard?hand:weapon(ctx,hand,angle);
 glove(ctx,hand,angle);
 return {ctx,tip,hand};
}
