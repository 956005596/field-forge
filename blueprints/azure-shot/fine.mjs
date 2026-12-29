import {drawFolds} from './folds.mjs';
// Coherent tapered brush strokes, sampled in the effect's own pixel space.
const {sin,cos,PI,abs,min,max,floor,round,hypot,exp}=Math;
const clamp=x=>max(0,min(1,x)),fract=x=>x-floor(x),rand=x=>fract(sin(x*125.91)*36971);
const glow='FGHIJKLMNOPQRSTUVWXYZklmnopqrstuvwxyz';
export const finePalette={a:'#2051b2',b:'#058cf0',c:'#14ddff',d:'#91ffff',e:'#fbffff',f:'#64b4ff',g:'#496dd0',h:'#556faf',i:'#85bde1',j:'#cedeff'};
for(const [j,s] of [...glow].entries()){
 const v=(j+1)/glow.length;
 finePalette[s]='#'+[40*v**2,191*v**1.35,254*v].map(n=>round(n).toString(16).padStart(2,'0')).join('');
}
function plane(w,h){
 const p=Array.from({length:h},()=>Array(w).fill('.'));
 function dot(x,y,c){x=round(x);y=round(y);if(x>=0&&x<w&&y>=0&&y<h)p[y][x]=c}
 function line(x,y,u,v,c){
  let steps=max(1,Math.ceil(max(abs(x-u),abs(y-v))));
  for(let i=0;i<=steps;i++)dot(x+(u-x)*i/steps,y+(v-y)*i/steps,c)
 }
 // Variable-width cubic brush with a pointed tip and a streak of reflected light.
 function brush([x,y,a,b,c,d,u,v],width,ink,rim,lo=0,hi=1){
  const n=Math.ceil((hypot(x-a,y-b)+hypot(a-c,b-d)+hypot(c-u,d-v))*1.4);
  for(let i=0;i<n;i++){
   const t=i/n;if(t<lo||t>hi)continue;
   const s=1-t,dx=s*s*(a-x)+2*s*t*(c-a)+t*t*(u-c),dy=s*s*(b-y)+2*s*t*(d-b)+t*t*(v-d);
   const length=hypot(dx,dy)||1,r=width*sin(t*PI)**.85*(1.4-.84*t);
   const px=s*s*s*x+3*s*s*t*a+3*s*t*t*c+t*t*t*u,py=s*s*s*y+3*s*s*t*b+3*s*t*t*d+t*t*t*v;
   const vx=dy*r/length,vy=-dx*r/length;
   line(px-vx,py-vy,px+vx,py+vy,ink);
   if(rim&&t>.05&&t<.9)line(px+vx*.41,py+vy*.41,px+vx,py+vy,rim);
  }
 }
 function slash(x,y,u,v,r,ink,rim){
  brush([x,y,(2*x+u)/3,(2*y+v)/3,(x+2*u)/3,(y+2*v)/3,u,v],r,ink,rim)
 }
 return {dot,line,brush,slash,p,rows:()=>p.map(row=>row.join(''))}
}
export function fineFrame(f,m){
 const {size:[w,h],origin:[x,y],target:[b],ground,launch,contact,release}=m;
 const layers=m.layers.map(()=>plane(w,h)),[light,core,fold,impact,dust]=layers;
 const hit=f-contact,tail=f-release,charge=clamp((f-3)/21),fade=clamp(1-tail/9);
 const on=clamp((f-launch+1)/3)*fade,burst=hit>=0?exp(-hit*.39):0;
 const end=x+(b-x)*clamp((f-launch)/(contact-launch));
 const start=x+(b-x)*clamp((tail-1)/8)**1.45;
 // Light falls off continuously across the source, flight path, paving and receiver.
 if(f>3&&tail<14)for(let j=2;j<h-2;j++)for(let i=2;i<w-2;i++){
  const dx=max(0,start-i,i-end),dy=abs(j-y);
  let l=.55*charge**2*fade*exp(-((i-x)**2+dy**2)/880);
  l+=on*exp(-(dx*dx/490+dy*dy/780))*.68;
  if(hit>=0)l+=clamp(1-tail/14)*(.72+burst)*exp(-((i-b)**2+dy**2)/1390);
  const below=abs(j-ground);
  l+=on*exp(-below*.13-dx*.05)*(.19+.12*sin(i*.053-f*.56))*(j>ground?.8:1);
  if(l>.017)light.dot(i,j,glow[min(glow.length-1,floor(l*32))])
 }
 if(charge>0&&f<=25){
  const size=2+13*charge**1.6;
  for(let j=0;j<12;j++){
   const q=fract(j*.381+f*.066),a=j*2.4+f*.036,t=size+47*(1-q);
   const px=x+cos(a)*t,py=y+sin(a)*t;
   fold.slash(px,py,px+cos(a+.3)*10,py+sin(a+.3)*10,sin(PI*q),j%3?'c':'e');
  }
  for(let j=0;j<4;j++){
   const a=f*.17+j*PI/2,r=size*(1.35+.45*sin(a));
   const arc=[0,.65,1.45,2.2].flatMap((t,k)=>[x+cos(a+t)*r*(k===3?.5:1.3),y+sin(a+t)*r]);
   fold.brush(arc,1.85*charge,'c','e')
  }
  for(let j=-20;j<=20;j++)for(let i=-20;i<=20;i++){
   const a=Math.atan2(j,i),q=hypot(i,j)/size+.09*sin(a*4-f*.6);
   if(q<1.12)core.dot(x+i,y+j,q<.68?'e':q<.9?'d':'c')
  }
 }

 if(on>0){
  // A thin white spine. The two edges break independently into flat tapered islands.
  for(let i=round(start);i<=end;i++){
   const tip=hit<0?Math.sqrt(clamp((end-i)/35)):1,base=.2+.8*clamp((i-start)/42)**.52;
   const r=(8+burst*7+1.1*sin(f*.57))*base*tip*on;
   for(const s of [-1,1]){
    const q=i-f*12+s*51;
    const a=sin(q*.047)+.56*sin(q*.129)+.29*sin(q*.34);
    const thick=r*(1+.12*a);
    for(let j=0;j<=thick*1.38;j++){
     const k=j/max(thick,.01),cut=sin(q*.072+j*.44)+.43*cos(q*.19-j*.87);
     if(k>1.03&&cut<.61)continue;
     if(tail>0&&j>2&&sin(i*.087+s*j*.27-f*1.1)+tail*.24>1.55)continue;
     core.dot(i,y+s*j,k<.61?'e':k<.8?'d':k<1.02?'c':'b')
    }
   }
  }
  drawFolds(fold,core,f,x,y,b,on,rand);
  for(let j=0;j<15;j++){
   const q=fract(rand(42+j)+f*(.025+rand(j)*.041)),u=x+q*(b-x);
   const s=j%2?1:-1,v=y+s*(8+rand(j+57)**2*34),l=5+rand(j)*36;
   if(u>end||u<start+5)continue;
   fold.slash(u,v,max(start,u-l),v+s*(rand(j)*6-3),(.24+rand(j+73)*.52)*on,j%4?'b':'d')
  }
  for(let j=0;j<h;j++)for(let i=0;i<w;i++)if(i<=start||i>=end)fold.p[j][i]='.';
  if(tail<1)for(const s of [-1,1])for(let j=0;j<5;j++){
   const seed=rand(46+j+8*s),age=fract(seed+(f-launch)*(.067+.072*seed));
   const power=sin(PI*age)*on;
   const l=17+29*seed+age*25,r=5+j*4.7+5*sin(age*PI+seed*3);
   fold.brush([x-2,y,x+7,y-s*r*.52,x+l*.53,y-s*r*1.41,x+l,y-s*r*.8],
    (3.6-j*.4)*power,j%2?'b':'c','e',age**3,1-(1-age)**3)
  }
 }
 if(hit>=0&&tail<11){
  const k=clamp(1-tail/11);
  for(const s of [-1,1]){
   // Rebound against the wall: big primary sheets, then separate chips.
   for(let j=0;j<5;j++){
    const q=fract(hit*.088+rand(j+31+s*18)),l=(16+rand(j+2)*49)*(1+.55*burst),r=12+rand(j+6)*24+12*burst;
    const path=[b,y,b-3-l*.15,y+s*r*.72,b-l*.49,y+s*r*1.13,b-l,y+s*r*.85];
    impact.brush(path,(4-j*.58)*k,j%2?'b':'c','e',q*q,min(1,q+.49))
   }
   impact.brush([b-14,y,b+4,y+s*4,b-4,y+s*18,b-18,y+s*(24+burst*14)],4*k,'d','e');
   if(hit<6)impact.slash(b+4,y,b-27,y+s*(39+hit*2),3*burst,'e');
   for(let j=0;j<15;j++){
    const q=fract(rand(j+17*s)+hit*.062),u=b-2-(14+rand(j+8)*59)*q**1.4,v=y+s*q*(10+rand(j+4)*35);
    impact.slash(u,v,u+q*8,v-s*(1+q*3),1.6*k*(1-q),'d','e')
   }
  }
  if(hit<9){
   const z=hit/9;
   for(const s of [-1,1]){
    const reach=(1-z)**.65;
    for(let j=0;j<8;j++){
     const l=rand(87+j+s*9),u=b-(16+l*87)*(1+.6*z),v=y+s*(s>0?44:78)*(1-.57*l)*(1+z*.34);
     impact.brush([b,y,b-6,y+s*14,(u+b)/2,v-s*5,u,v],(2+3*rand(45+j))*reach,'c','e',z**.75,1)
    }
    impact.brush([b-1,y,b+11,y+s*31,b-37-z*52,y+s*58,b-58-z*75,y+s*44],4*reach,'b','d',z*.8,1)
   }
   impact.brush([b-14-64*z,y-30-39*z,b+9,y-14,b+2,y+19,b-10-61*z,y+28+28*z],(1-z)*3,'c','e');
  }
  impact.slash(b-20,y,b+5,y,8*k,'e');
  impact.slash(b-1,y-27*k,b+2,y+24*k,2*k,'e')
 }
 for(let j=0;j<29;j++){
  const age=hit-2-floor(rand(j+2)*34),t=age/19;
  if(t<0||t>=1)continue;
  const vx=1.5+rand(j+6)*5,vy=-2-rand(j+4)*5;
  const u=b-vx*age,v=y+age*(vy+.32*age);
  if(v>ground)continue;
  dust.slash(u,v,u+vx*(2-t),v-(vy+.64*age)*(2-t),1.24*(1-t),t<.5?'E':'9')
 }
 for(let j=0;j<32;j++){
  const age=f-33-j;if(age<0||age>=16)continue;
  const t=age/16,u=b-3-(17+114*rand(j))*t,v=ground+6*rand(j+7)-t*t*(4+14*rand(j+33));
  const a=sin(PI*t);
  dust.brush([u+23*a,v,u+7*a,v-4*a,u,v+5*a,u-16*a,v-4*a],a*2.4,age<7?'i':'h',age<6?'d':null)
 }
 return layers.map(s=>s.rows())
}
