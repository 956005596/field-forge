// Integer scan conversion on FF's indexed sprite grid. No antialiasing or resampling.
export const W=256,H=192,ground=174;
export const palette=Object.fromEntries(Object.entries({
 k:'100f21',d:'1a182e',D:'252441',n:'343353',N:'494a70',b:'63698e',B:'8b99bb',i:'bfd3e8',I:'e5f2ff',w:'fffdfa',
 h:'654645',s:'ac5b4c',S:'e09268',f:'ffc793',F:'ffe3b7',
 l:'462539',g:'834331',G:'c17538',y:'f6b951',Y:'ffeb94',
 a:'451635',r:'811539',R:'ba1e3c',c:'f63b3d',C:'ff784a',
 t:'13324a',T:'135975',u:'108da2',U:'24d2da',v:'9dfff7',
 z:'304595',Z:'237eda',q:'2acaff',Q:'bafaff'
}).map(([s,v])=>[s,'#'+v]));
export const add=([x,y],[u,v])=>[x+u,y+v],sub=([x,y],[u,v])=>[x-u,y-v],mul=([x,y],s)=>[x*s,y*s];
export const mix=(a,b,t)=>add(a,mul(sub(b,a),t)),dir=a=>[Math.cos(a*Math.PI/180),Math.sin(a*Math.PI/180)];
export const normal=([x,y])=>[-y,x];
export function unit(a){return mul(a,1/(Math.hypot(...a)||1))}
export function hinge(a,b,len1,len2,side){
 const d=Math.max(.1,Math.hypot(...sub(b,a))),axis=unit(sub(b,a));
 const u=(len1*len1-len2*len2+d*d)/(2*d);
 return add(add(a,mul(axis,u)),mul(normal(axis),side*Math.sqrt(Math.max(0,len1*len1-u*u))));
}
export function canvas(width=W,height=H){
 const grid=Array.from({length:height},()=>Array(width).fill('.'));
 function dot(x,y,c){
  x=Math.round(x);y=Math.round(y);
  if(x<=0||x>=width-1||y<=0||y>=height-1)throw Error('pixel outside safe border '+[x,y,c]);
  grid[y][x]=c
 }
 function stroke(c,a,b){
  const [x,y]=a.map(Math.round),[u,v]=b.map(Math.round),n=Math.max(Math.abs(x-u),Math.abs(y-v),1);
  for(let t=0;t<=n;t++)dot(x+(u-x)*t/n,y+(v-y)*t/n,c);
 }
 function fill(c,pts,border){
  const ys=pts.map(p=>p[1]);
  for(let j=Math.ceil(Math.min(...ys));j<=Math.max(...ys);j++){
   const xs=[];
   for(let i=0;i<pts.length;i++){
    const [x,y]=pts[i],[u,v]=pts[(i+1)%pts.length];
    if((y>j)!=(v>j))xs.push(x+(j-y)*(u-x)/(v-y));
   }
   xs.sort((a,b)=>a-b);
   for(let i=0;i<xs.length;i+=2)for(let x=Math.ceil(xs[i]);x<=xs[i+1];x++)dot(x,j,c);
  }
  pts.forEach((p,i)=>stroke(border||c,p,pts[(i+1)%pts.length]));
 }
 function pen(origin,ex=[1,0],ey=normal(ex)){
  const pos=(x,y)=>add(origin,add(mul(ex,x),mul(ey,y)));
  function points(a){const p=[];for(let j=0;j<a.length;j+=2)p.push(pos(a[j],a[j+1]));return p}
  return {pos,p:(c,...a)=>fill(c,points(a)),o:(c,...a)=>fill(c,points(a),'k'),
   l:(c,...a)=>{const pts=points(a);pts.slice(1).forEach((v,i)=>stroke(c,pts[i],v))},
   dot:(c,x,y)=>dot(...pos(x,y),c)}
 }
 function strip(c,points,widths,border){
  const a=[],b=[];
  for(let j=0;j<points.length;j++){
   const offset=mul(normal(unit(sub(points[Math.min(j+1,points.length-1)],points[Math.max(j-1,0)]))),widths[j]);
   a.push(add(points[j],offset));b.push(sub(points[j],offset));
  }
  fill(c,[...a,...b.reverse()],border);
 }
 return {grid,fill,stroke,strip,pen,rows:()=>grid.map(r=>r.join(''))};
}
