import {add,sub,mul,mix,dir} from '../frostblade/ink.mjs';
import {rig2d,rotate} from '../../tools/rig2d.mjs';
const {sin,PI,min,max}=Math;
const clamp=t=>max(0,min(1,t));
const smooth=t=>t*t*(3-2*t);
export const count=60, fps=24;
export const clips=[{name:'斜斩',start:0,hit:13,end:18},{name:'反撩',start:19,hit:25,end:30},{name:'突刺',start:31,hit:39,end:59}];
// Frame, pelvis displacement, torso pitch, wrist relative to sword shoulder,
// blade angle, forward foot travel, backward pull of the free arm.
const keys=[
 [0,0,0,0,-100,344,36.5,0,0],
 [3,-15,13,-4,-133,306,12,0,5],
 [7,-58,14,-8,-206,187,-52,0,20],
 [9,-63,25,-10,-226,96,-104,0,20],
 [10,-39,13,-8,-193,31,-115,22,15],
 [11,3,-6,0,-94,-70,-102,69,8],
 [12,66,-11,9,143,-152,-58,136,40],
 [13,121,8,16,316,5,-7,181,125],
 [14,144,28,20,332,89,27,184,168],
 [15,154,42,22,295,153,49,184,192],
 [17,156,47,23,241,216,55,184,190],
 [19,134,52,19,158,246,53,184,142],
 [21,91,65,13,29,298,53,184,69],
 [22,81,72,10,-47,313,56,184,40],
 [23,99,63,12,75,317,46,184,61],
 [24,128,40,15,239,246,16,184,111],
 [25,156,10,15,348,103,-32,184,161],
 [26,163,-5,12,335,-52,-65,184,208],
 [28,150,-10,7,280,-90,-77,184,208],
 [30,116,7,3,195,-64,-65,184,164],
 [32,74,29,-2,83,54,-40,184,87],
 [34,44,52,-5,-49,162,-16,184,28],
 [36,41,58,-6,-130,193,-8,184,0],
 [37,72,53,-1,-50,174,-8,205,44],
 [38,151,30,9,164,129,-7,260,136],
 [39,211,26,20,357,63,-7,306,208],
 [40,227,29,22,365,69,-7,317,230],
 [42,224,33,22,359,76,-6,317,235],
 [44,217,38,20,332,85,-4,317,226],
 [47,185,39,17,252,127,7,317,196],
 [50,145,36,13,136,199,16,278,139],
 [53,76,19,6,20,267,27,145,72],
 [56,16,4,2,-78,330,34,26,17],
 [58,3,1,0,-95,341,36,0,5],
 [59,0,0,0,-100,344,36.5,0,0]
];
function sample(frame){
 const i=keys.findIndex(k=>k[0]>=frame);
 if(i<=0)return keys[0];
 const a=keys[i-1],b=keys[i],u=(frame-a[0])/(b[0]-a[0]);
 return a.map((n,j)=>n+(b[j]-n)*u);
}
function lift(f,start,end,h){
 return f>start&&f<end?h*sin(PI*(f-start)/(end-start)):0;
}
// The foot and hand targets are animation controls. All rendered positions
// below come from the resulting hierarchy, including the weapon sockets.
const rad=Math.PI/180;
const bladeRest=Math.atan2(.595,.804);
const bladeTip=add([471,733],mul(dir(bladeRest/rad),743));
export const skeleton=[
 ['pelvis',null,[675,570]],['chest','pelvis',[650,365]],['head','chest',[640,246]],
 ['shoulder','chest',[505,340]],['elbow','shoulder',[434,481]],['wrist','elbow',[405,684]],
 ['sword','wrist',[405,684]],['guard','sword',[471,733]],['tip','guard',bladeTip],
 ['freeShoulder','chest',[765,362]],['freeElbow','freeShoulder',[817,499]],['freeWrist','freeElbow',[929,651]],
 ['rearHip','pelvis',[532,604]],['rearKnee','rearHip',[437,867]],['rearAnkle','rearKnee',[309,1134]],
 ['leadHip','pelvis',[795,608]],['leadKnee','leadHip',[866,848]],['leadAnkle','leadKnee',[873,1106]],
 ['scarf','chest',[501,258]],['tail','scarf',[294,295]],['hem','pelvis',[488,709]]
];
export function comboPose(frame){
 const [,dx,dy,pitch,hx,hy,degrees,step,pull]=sample(frame);
 const rest=frame===0||frame===count-1;
 const rig=rig2d(skeleton),{world,bind,set,point:attach,reach}=rig;
 const get=name=>world[name].position;
 const foot=[step,-lift(frame,9,14,63)-lift(frame,36,40,47)-lift(frame,48,58,76)];
 const rear=bind.rearAnkle.position;
 const lead=add(bind.leadAnkle.position,foot);
 // Limit pelvis travel to keep the braced rear foot planted.
 let pelvis=[675+dx,570+dy];
 for(let i=0;i<4;i++){
  for(const [name,knee,ankle,target] of [['rearHip','rearKnee','rearAnkle',rear],['leadHip','leadKnee','leadAnkle',lead]]){
   const distance=Math.hypot(...bind[knee].offset)+Math.hypot(...bind[ankle].offset)-.5;
   const vector=sub(add(pelvis,bind[name].offset),target);
   const d=Math.hypot(...vector);
   if(d>distance)pelvis=add(sub(target,bind[name].offset),mul(vector,distance/d));
  }
 }
 set('pelvis',0,pelvis);
 set('chest',pitch*rad,rotate(bind.chest.offset,pitch*rad));
 set('head',-pitch*.7*rad);
 if(!rest){
  reach('rearHip','rearKnee','rearAnkle',rear,-1);
  reach('leadHip','leadKnee','leadAnkle',lead,-1);
  set('rearAnkle',-world.rearKnee.angle);
  set('leadAnkle',-world.leadKnee.angle);
  reach('shoulder','elbow','wrist',add(get('shoulder'),[hx,hy]),1);
  reach('freeShoulder','freeElbow','freeWrist',add(get('freeShoulder'),[164-pull*.65,289-pull*.23]),-1);
 }
 const grip=get('wrist');
 const angle=rest?bladeRest:min(degrees*rad,Math.asin(clamp((1180-grip[1])/825)));
 set('wrist',angle-bladeRest-world.elbow.angle);
 const prev=sample(max(0,frame-4));
 const drag=clamp((dx-prev[1])/250);
 const wave=sin(frame*PI/12)*sin(PI*frame/59);
 const swing=sin(PI*frame/59);
 set('scarf',(-pitch*.48+drag*10+wave*3)*rad);
 set('tail',(drag*6+wave*4)*rad);
 set('hem',(drag*13+wave*4)*rad);
 function blend(a,b,pos,t){return mix(attach(a,pos),attach(b,pos),smooth(clamp(t)))}
 function point(part,x,y){
  const pos=[x,y];
  if(part==='grip')return attach('wrist',pos);
  if(part==='guardPlate')return attach('chest',pos);
  if(part==='boots'||part==='trousers'){
   const leg=x>688?'lead':'rear';
   const thigh=leg+'Hip',shin=leg+'Knee',ankle=leg+'Ankle';
   const h=bind[thigh].position[1],k=bind[shin].position[1],a=bind[ankle].position[1];
   if(y<h+65)return blend('pelvis',thigh,pos,(y-h+55)/120);
   if(y<k+70)return blend(thigh,shin,pos,(y-k+70)/140);
   return blend(shin,ankle,pos,(y-a+95)/105);
  }
  if(part==='arms'){
   if(y<452)return attach('freeShoulder',pos);
   if(y<610)return blend('freeShoulder','freeElbow',pos,(y-452)/92);
   return blend('freeElbow','freeWrist',pos,(y-610)/55);
  }
  if(part==='hair'||part==='face'){
   const p=attach('head',pos);
   if(part==='hair'){
    const w=clamp((610-x)/220);
    p[0]-=w*(drag*34+wave*8);
    p[1]+=w*(wave*15+drag*34);
   }
   return p;
  }
  if(part==='scarf'){
   const p=blend('tail','scarf',pos,(x-240)/180),w=clamp((492-x)/485);
   return [p[0]-w*drag*50,p[1]-w*sin(frame*.54-w*4.8)*32*swing];
  }
  if(part==='coat'&&y>570)return blend('pelvis','hem',pos,(y-570)/210);
  if(part==='sash'&&y>580){
   const p=attach('pelvis',pos),w=clamp((y-580)/280);
   return [p[0]-w*(drag*75+wave*18),p[1]-w*drag*37];
  }
  return blend('chest','pelvis',pos,(y-385)/180);
 }
 return {point,angle,guard:get('guard'),tip:get('tip'),grip,elbow:get('elbow'),shoulder:get('shoulder'),
  foot,blink:false,rest,rig};
}
