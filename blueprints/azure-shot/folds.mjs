// Birth, axial position, lifetime, radius, inclination, phase and spin in turns.
// The longer ribbons carry the main rotation. Short ones follow in their wake.
const events=[
 [24,.03,14,48,.75,.62,.64],
 [27,.38,9,26,-.48,.21,-.45],
 [29,.53,15,43,.54,.57,.69],
 [31,.16,18,54,-.72,.17,-.72],
 [35,.69,11,32,.33,.25,.56],
 [39,.40,14,38,.85,.77,.61],
 [42,.06,11,29,-.42,.18,-.5],
 [45,.55,17,51,-.68,.81,-.77],
 [47,.12,18,55,.62,.28,.71],
 [50,.32,10,27,.49,.84,.48],
 [56,.24,13,41,-.53,.37,-.65],
 [58,.65,12,35,.55,.57,.55],
 [62,.05,12,44,.82,.13,.65]
];
const {sin,cos,PI,max,min,round,hypot}=Math;
const clamp=v=>min(1,max(0,v));

export function drawFolds(fold,core,f,x,y,b,on,rand){
 const depth=new Float32Array(fold.p.length*fold.p[0].length).fill(-Infinity);
 const stride=fold.p[0].length;
 function paint(px,py,z,color){
  const i=round(px),j=round(py);
  if(i<x||i>b||j<1||j>=fold.p.length-1)return;
  if(z<0&&core.p[j][i]!=='.')return;
  const index=j*stride+i;
  if(depth[index]>z)return;
  depth[index]=z;
  fold.p[j][i]=color;
 }
 for(const [i,[birth,pos,life,radius,tilt,phase,spin]] of events.entries()){
  const t=(f-birth)/life;
  if(t<=0||t>=1)continue;
  const seed=rand(711+i),direction=Math.sign(spin);
  const strength=sin(PI*t)**.61*on;
  const stretch=sin(PI*t)**.37;
  const reach=radius*(.24+.79*(1-(1-t)**3))*on;
  const center=x+pos*(b-x)+(42+seed*46)*t;
  const theta=2*PI*(phase+spin*(t+.105*sin(PI*t)));
  const span=(radius>36?4.85+seed*1.95:2.65+seed*1.4)*stretch;
  const pitch=(radius>36?72:58)*(.66+seed*.5)*stretch;

  // A helical strip with a tapered tail. Perspective enlarges the near edge.
  function project(u,offset=0){
   const angle=theta+direction*span*(u-.5);
   const v=sin(angle),z=cos(angle);
   const radiusAtPoint=reach*(.81+.17*sin(PI*u)+.04*sin(6*u-i)+offset);
   const depth=radiusAtPoint*z;
   const perspective=1/(1-depth/205);
   const axial=pitch*(u-.5)+radiusAtPoint*(tilt*.63*v+.48*z);
   return [center+axial*perspective,y+radiusAtPoint*v*perspective,depth];
  }
  let previous=project(0);
  for(let step=1;step<=360;step++){
   const u=step/360,[px,py,z]=project(u);
   const dx=px-previous[0],dy=py-previous[1];
   previous=[px,py,z];
   const length=hypot(dx,dy)||1;
   const nx=dy/length*direction,ny=-dx/length*direction;
   const face=clamp(.44+.46*cos(6*u-3*t+i)+.22*z/reach);
   const width=strength*sin(PI*u)**.67*(1.05+face*5.2)*(1+z/130);
   const edge=sin(18*u-i+4*t);
   const gleam=cos(9*u+5*t+i);
   const back=z<0;
   for(let w=-width;w<=width;w+=.45){
    const v=w/width;
    if(u<.23&&v<-.3&&edge>.34)continue;
    if(u>.65&&v<.25&&sin(31*u-5*t+i)>.65)continue;
    let color=back?'b':'c';
    if(v<-.35+.18*edge)color=back?'a':'b';
    if(v<-.68&&z>0)color='a';
    if(v>.38+.17*edge)color=back?'c':'d';
    if(v>.76&&gleam>-.22)color=back?'d':'e';
    if(gleam>.77&&v>.08)color='e';
    paint(px+nx*w,py+ny*w,z,color);
   }
   if(width>.35&&gleam>-.74)paint(px+nx*width,py+ny*width,z,back?'d':'e');
   if(seed>.19&&u>.12&&u<.77&&edge>-.48){
    const [sx,sy,sz]=project(u,.15);
    paint(sx,sy,sz,gleam>.15?'e':'c')
   }
  }
  // Short streaks peel off along the tangent of the moving ribbon.
  for(let j=0;j<3;j++){
   const age=t-.26-j*.15;
   if(age<0||age>.34)continue;
   const u=.21+rand(i*13+j)*.55;
   const [px,py]=project(u,.05+age*.72);
   const [nextX,nextY]=project(u+.02,.05+age*.72);
   const speed=hypot(nextX-px,nextY-py)||1;
   const vx=(nextX-px)/speed,vy=(nextY-py)/speed;
   const a=sin(PI*age/.34)*strength;
   const sx=px+age*37,sy=py;
   fold.slash(sx,sy,sx-(vx*11+8)*a,sy-vy*11*a,1.6*a,j%2?'c':'e')
  }
 }
}
