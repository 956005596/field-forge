import {readFileSync,writeFileSync,mkdirSync} from 'node:fs';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';
import {strict as assert} from 'node:assert';
import {decodeAtlas} from '../../tests/support/atlas.mjs';
import {fineFrame,finePalette} from './fine.mjs';
const fine=process.argv.includes('--fine'),scale=fine?2:1;
const root=fileURLToPath(new URL('../../',import.meta.url)),dir=root+(fine?'previews/azure-shot-fine/':'previews/azure-shot/');
mkdirSync(dir,{recursive:true});
const W=288,H=112,N=96,cols=12/scale,fps=30,X=54,Y=59,B=245,ground=77;
const {sin,cos,PI,round,floor,abs,max,min,hypot}=Math;
const sat=t=>max(0,min(1,t)),frac=t=>t-floor(t),rnd=i=>frac(sin(i*251.34+2)*14631.8);
const palette={};
function ramp(keys,list){list.split(' ').forEach((c,i)=>palette[keys[i]]='#'+c)}
ramp('0123456789','080d21 0d142b 101c38 14254a 193060 243f70 325584 497099 648eb0 98bede');
ramp('abcde','183f92 176cde 17baff 6cf9ff eeffff');
ramp('fghij','303051 544971 8b7196 e7a471 ffe3ad');
ramp('ABCDE','14214c 265092 3d8cb4 76cada b8f8ff');
ramp('FGHIJKLMNO','010419 020920 031135 041c49 05255d 072f75 0a4297 1453b1 2374cc 419dde');
function surface(){
 const p=Array.from({length:H},()=>Array(W).fill('.'));
 function dot(x,y,c){x=round(x);y=round(y);if(x>=0&&x<W&&y>=0&&y<H)p[y][x]=c}
 function line(x,y,u,v,c){
  const n=max(1,Math.ceil(max(abs(u-x),abs(y-v))));
  for(let i=0;i<=n;i++)dot(x+(u-x)*i/n,y+(v-y)*i/n,c);
 }
 function rect(x,y,w,h,c){for(let j=0;j<h;j++)line(x,y+j,x+w-1,y+j,c)}
 function oval(x,y,w,h,c){
  if(h<=0||w<=0)return;
  for(let j=-floor(h);j<=h;j++){
   const r=w*Math.sqrt(1-(j/h)**2);line(x-r,y+j,x+r,y+j,c)
  }
 }
 function stroke(fn,width,c,steps=60){
  let prev=fn(0);
  for(let j=1;j<=steps;j++){
   const t=j/steps,[x,y]=fn(t),[a,b]=prev,r=width(t),l=hypot(x-a,y-b)||1;
   if(r>.1){
    const n=max(1,Math.ceil(l));
    for(let k=1;k<=n;k++){
     const u=a+(x-a)*k/n,v=b+(y-b)*k/n;
     line(u-(y-b)*r/l,v+(x-a)*r/l,u+(y-b)*r/l,v-(x-a)*r/l,c)
    }
   }
   prev=[x,y]
  }
 }
 return {dot,line,oval,rect,stroke,p,rows:()=>p.map(a=>a.join(''))}
}
function save(name,rows){
 const r=spawnSync(root+(process.platform === 'win32' ? 'ff.exe' : 'ff'),['sprite','-','--out',dir+name+'.png'],{input:JSON.stringify({palette,rows}),encoding:'utf8',maxBuffer:16<<20});
 if(r.status!==0)throw Error(r.stderr+r.stdout);
}
function stage(){
 const {line,dot,rect,oval,rows}=surface();
 for(let y=0;y<ground;y++)line(0,y,W-1,y,String(min(7,1+floor(y/10))));
 for(let i=0;i<48;i++)dot(rnd(i)*W,rnd(i+48)*36,i%5?'6':'9');
 oval(168,25,22,22,'4');oval(168,25,18,18,'6');oval(168,25,15,15,'9');oval(168,25,14,14,fine?'8':'E');
 for(let i=0;i<14;i++)rect(110+rnd(i)*90,27+rnd(i+4)*12,8+rnd(i+2)*42,1,'7');
 for(let j=0;j<3;j++)for(let x=0;x<W;x++){
  const y=43+12*j+9*sin(x*.042+j*4)+4*cos(x*.11+j)+rnd(x)*2;
  line(x,y,x,78,'532'[j])
 }
 for(let x of [6,65,102,213,278]){
  const y=19+floor(23*rnd(x));
  rect(x,y,8,72-y,'2');rect(x+6,y,2,72-y,'4');
  rect(x-2,y,12,3,'3');rect(x-2,y,12,1,'6');rect(x-1,y+6,10,2,'4')
 }
 for(let x=0;x<W;x+=21){rect(x,65,4,10,'1');rect(x-1,64,6,1,'5')}
 rect(0,68,W,2,'1');rect(0,72,W,40,'1');
 for(const y of [72,76,82,91,104]){
  rect(0,y,W,1,'4');rect(0,y+1,W,1,'0');
  for(let x=(y%4)*18;x<W;x+=56)line(x,y+1,x+(x-144)*.03,y+5,'0');
 }
 for(let i=0;i<45;i++)rect(rnd(i)*W,78+rnd(i+23)*31,2+rnd(i+6)*20,1,i%3?'2':'3');
 for(const x of [12,272]){
  rect(x-5,0,11,75,'0');rect(x-3,0,3,74,'2');
  for(const y of [5,12,66,70]){rect(x-8,y,17,3,'1');rect(x-8,y,17,1,'5')}
  rect(x-14,13,29,2,'1');
  const lamp=x===12?25:259;
  line(lamp,14,lamp,22,'0');rect(lamp-3,22,7,10,'g');rect(lamp-2,23,5,8,'i');rect(lamp-1,24,3,6,'j');rect(lamp,32,1,4,'i')
 }
 rect(B,35,14,43,'0');rect(B+1,35,10,41,'3');rect(B,35,2,40,'6');
 for(const y of [34,38,70,75]){rect(B-2,y,18,3,'2');rect(B-2,y,18,1,'7')}
 for(let i=0;i<=6;i++){dot(B+6-abs(i-3),52+i,'i');dot(B+6+abs(i-3),52+i,'i')}
 oval(38,ground,18,2,'0');
 return rows()
}
save('stage',stage());
const archer=root+'previews/woodland-archer/',idle=JSON.parse(readFileSync(archer+'idle.json'));
const width=W*scale,height=H*scale;
if(fine)Object.assign(palette,finePalette);
const manifest={scale,size:[width,height],frames:N,cols,fps,origin:[X*scale,Y*scale],target:[B*scale,Y*scale],ground:ground*scale,launch:24,contact:31,release:65,layers:['light','core','fold','impact','dust'],idle};
function draw(f){
 const light=surface(),core=surface(),fold=surface(),impact=surface(),dust=surface();
 const charge=sat((f-3)/21),reach=sat((f-24)/7),end=X+reach*(B-X);
 const hit=f-31,tail=f-65,life=sat(1-tail/8),power=sat((f-23)/3)*life;
 const rad=(7+.7*sin(f*.8)+4*Math.exp(-abs(hit)*.45))*power;
 // Indirect light is confined to the occupied length of the beam.
 for(let y=0;y<H;y++)for(let x=0;x<W;x++){
  const a=hypot(x-X,y-Y),b=hypot(x-B,y-Y);
  const lateral=max(0,X-x,x-end);
  let v=charge*life*max(0,1-a/29)**2;
  v+=power*max(0,1-lateral/17)**2*(max(0,1-abs(y-Y)/26)**2*.87+max(0,1-abs(y-ground)/6)**2*.32);
  if(hit>=0)v+=max(0,1-b/40)**2*(hit<2?1.8:1.1)*sat(1-tail/11);
  if(v>.045)light.dot(x,y,'FGHIJKLMNO'[min(9,floor(v*10))])
 }
 if(f>=4&&f<26){
  const r=1+7*charge;
  for(const [scale,c] of [[1.25,'b'],[1,'d'],[.7,'e']])core.oval(X,Y,r*scale,r*scale,c);
  for(let j=0;j<9;j++){
   const q=frac(f/14+j*.371),a=j*2.4+f*.078,d=r+22*(1-q);
   core.line(X+cos(a)*d,Y+sin(a)*d,X+cos(a+.12)*(d+4),Y+sin(a+.12)*(d+4),j%3?'d':'e')
  }
  for(const s of [-1,1])fold.stroke(t=>[X+s*(r+5)*cos(f*.21+t*2.2),Y+s*(r+5)*sin(f*.21+t*2.2)],t=>sin(PI*t),'d')
 }
 if(f>=24&&life>0){
  for(let x=X;x<=end;x++){
   const u=(x-X)/(B-X),q=x-f*11;
   const gap=tail>0?max(0,tail*.19+.53*sin(q*.21)+.25*sin(q*.53)-.35):0;
   const cap=hit>=0?1:Math.sqrt(sat((end-x)/18));
   const width=cap*rad*(.55+.45*sin(PI*u)**.45)*(1+.08*cos(q*.24)+.07*sin(q*.43))-gap*6;
   if(width<=0)continue;
   for(const [scale,c] of [[1.23,'b'],[1,'c'],[.82,'d'],[.57,'e']]){
    let r=width*scale;core.line(x,Y-r,x,Y+r,c);
   }
  }
  // Phase-shifted spiral arcs alternate behind and in front of the white core.
  for(let j=0;j<6;j++){
   const a=X-40+j*55+((f*4)%55),sign=(j+floor(f*4/55))%2===0?1:-1;
   const path=t=>[a+47*t,Y+sign*(12+sin(a*.07+f*.14)*3)*sin(t*PI*1.33-.4)];
   const width=t=>{const x=a+t*47;return x>=X+3&&x<end-(hit>=0?3:15)?life*(sin(PI*t)**1.7)*(1.9+.9*sin(t*7+f*.3)):0};
   fold.stroke(path,width,'b');
   fold.stroke(t=>{let [x,y]=path(t);return [x,y-sign]},t=>width(t)*.64,'d');
  }
  for(let j=0;j<22;j++){
   const x=X+frac(j*.617+f*.073)*(B-X);
   if(x>end-4)continue;
   const y=Y+(j%2?1:-1)*(6+rnd(j)*14);
   fold.line(x,y,max(X,x-2-16*rnd(j+77)*life),y+(j%3-1),j%4?'c':'e')
  }
  if(reach>.15)for(const s of [-1,1])for(let j=0;j<3;j++)
   fold.stroke(t=>[X-3+t*(15+6*j),Y+s*(j*3*t+sin(t*2.4)*8)],t=>life*1.5*sin(t*PI),j===0?'e':'c')
 }
 if(hit>=0&&tail<10){
  const k=sat(1-tail/10),burst=1+.6*Math.exp(-hit*.4);
  for(let j=0;j<13;j++){
   const q=hit<3?(hit+1)/3:frac((hit-3)/13+rnd(j+21)),sign=j%2?1:-1;
   const r=(10+rnd(j)*23)*burst;
   const arc=t=>[B-1-r*(.12*t+.87*t*t),Y+sign*(r*(.96*t-.25*t*t))];
   impact.stroke(t=>arc(q*t),t=>sin(PI*t)*k*(1-q*.75)*3,j%3?'c':'e');
   impact.oval(...arc(q),1.2*k,1.2*k,'d')
  }
  for(const [size,c] of [[1,'c'],[.74,'d'],[.46,'e']])impact.oval(B-1,Y,6*size*k,14*size*k*burst,c);
  if(hit<5)for(const sign of [1,-1])
   impact.stroke(t=>[B-1-22*t,Y+sign*t*31],t=>3*(1-t)*(1-hit/5),'e')
 }
 // Ground response lags the strike and outlives the last glowing fragments.
 for(let j=0;j<32;j++){
  const age=f-33-j;
  if(age<0||age>16)continue;
  const t=age/16,x=B-5-(18+60*rnd(j))*t,y=ground+2+3*rnd(j+3)-t*(3+11*rnd(j+8));
  const w=sin(PI*t)*(3+5*rnd(j+7));
  dust.oval(x,y,w,w*.38,'4');dust.oval(x-1,y-1,w*.8,w*.22,age<7?'C':'5');
  if(age<10)dust.line(x-6,y-2,x-3,y-2,'D')
 }
 return [light,core,fold,impact,dust].map(s=>s.rows());
}
const frames=Array.from({length:N},(_,i)=>fine?fineFrame(i,manifest):draw(i));
for(const [k,name] of manifest.layers.entries()){
 let rows=[];
 for(let i=0;i<N;i+=cols)for(let y=0;y<height;y++)rows.push(frames.slice(i,i+cols).map(f=>f[k][y]).join(''));
 save(name,rows);
 const {w,h,rgba}=decodeAtlas(dir+name+'.png');
 assert.equal(w,cols*width);assert.equal(h,height*N/cols);
 for(let i=0;i<N;i++){
  let pixels=0;
  for(let y=0;y<height;y++)for(let x=0;x<width;x++){
   const a=rgba[4*((floor(i/cols)*height+y)*w+i%cols*width+x)+3];
   if(a){pixels++;assert(x>0&&x<width-1&&y>0&&y<height-1)}
  }
  if(i===0||i===95||k===3&&i<31||k===4&&i<33)assert.equal(pixels,0);
  if(i===40)assert(pixels>0)
 }
}
writeFileSync(dir+'shot.json',JSON.stringify(manifest,null,2));
const files=['stage.png',...manifest.layers.map(l=>l+'.png')].map(n=>dir+n).concat(archer+idle.image);
const urls=files.map(f=>'data:image/png;base64,'+readFileSync(f).toString('base64'));
writeFileSync(dir+'index.html',readFileSync(new URL('view.html',import.meta.url),'utf8').replace('/*DATA*/',()=>JSON.stringify({manifest,urls})));
