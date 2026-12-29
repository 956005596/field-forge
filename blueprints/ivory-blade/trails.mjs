import {canvas,add,sub,mix,mul} from '../frostblade/ink.mjs';
export function trail(frame,sockets,w,h){
 const art=canvas(w,h);
 const start=frame>=11&&frame<=17?11:frame>=23&&frame<=28?23:-1;
 if(start<0)return art.rows();
 const end=start===11?15:26;
 const a=Math.max(start,frame-4),b=Math.min(frame,end);
 const colorFade=frame>end+1;
 const pts=[];
 // Smooth the recorded sweep without changing any keyed blade position.
 const curve=(l,a,b,r,t)=>a+.5*t*(b-l+t*(2*l-5*a+4*b-r+t*(3*(a-b)+r-l)));
 const angleAt=i=>{
  const v=sub(sockets[i].tip,sockets[i].guard);
  return Math.atan2(v[1],v[0]);
 };
 for(let i=a;i<b;i++){
  const u=sockets[i],v=sockets[i+1];
  const vector=sub(u.tip,u.guard);
  const before=sockets[i-1],after=sockets[i+2];
  const radius=Math.hypot(...vector);
  for(let j=0;j<12;j++){
   const t=j/12,theta=curve(angleAt(i-1),angleAt(i),angleAt(i+1),angleAt(i+2),t);
   const guard=u.guard.map((n,k)=>curve(before.guard[k],n,v.guard[k],after.guard[k],t));
   const axis=[Math.cos(theta),Math.sin(theta)];
   const outer=add(guard,mul(axis,radius+1));
   const speed=Math.min(1,(i+t-a)/1.4);
   const width=(colorFade?4:9)*speed*(.74+.26*Math.sin(t*Math.PI));
   pts.push({outer,axis,width});
  }
 }
 for(let i=1;i<pts.length;i++){
  const p=pts[i-1],q=pts[i];
  const at=(p,n)=>add(p.outer,mul(p.axis,-p.width*n));
  const band=(c,a,b)=>art.fill(c,[at(p,a),at(q,a),at(q,b),at(p,b)]);
  band('u',.55,1);
  band('i',.14,.55);
  band(colorFade?'i':'w',0,.14);
 }
 return art.rows();
}
