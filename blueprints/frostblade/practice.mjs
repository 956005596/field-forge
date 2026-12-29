import {actor} from './actor.mjs';
import {dir} from './ink.mjs';
import {readFileSync,writeFileSync} from 'node:fs';

function helm(ctx,at,lean){
 const {o,p,l}=ctx.pen(at,dir(lean*.65));
 o('d',-13,9,-15,-5,-10,-14,1,-17,10,-13,15,-4,12,11,5,16,-5,12);
 p('N',-12,-5,-8,-12,0,-15,8,-12,13,-5,0,-2);
 p('b',-8,-9,0,-14,6,-12,1,-11,-2,-6);
 o('g',-12,-4,-16,-17,-6,-8,6,-5,15,-7,12,-2,3,1);
 l('y',-14,-13,-8,-6,5,-3,13,-5);
 p('k',-4,0,14,-2,10,5,4,7);
 l('c',0,1,7,3,12,0);l('Y',4,1,8,2,11,0);
 p('n',-8,1,6,6,12,3,10,11,5,14,-7,10);
 l('G',-9,0,4,6,5,14);l('b',7,6,10,4,9,9);
 o('r',-4,-14,-10,-22,-22,-22,-34,-13,-39,1,-30,-6,-34,3,-21,-10,-11,-13);
 p('R',-7,-17,-16,-20,-24,-17,-33,-8,-21,-14);
 l('c',-11,-20,-19,-21,-27,-16);
}
export function practice(out,png,meta,rest,low,high){
 const poses=[[6,103,22,25],[9,105,24,22],[-10,107,14,34],[-19,109,9,38],[-22,100,0,42],[-27,106,-5,40],[16,124,22,30]];
 const guards=poses.map(([lean,y,gx,gy])=>actor({guard:helm,x:96,y,lean,grip:[gx,gy],off:[31,12],front:124,back:72,wind:-6,wave:0,angle:0}).ctx.rows());
 const swaps={t:'a',T:'r',u:'R',U:'c',v:'C',B:'G',i:'y',I:'Y'};
 png('guard',guards[0].map((_,y)=>guards.map(g=>g[y].replace(/[tTuUvBiI]/g,v=>swaps[v])).join('')));
 const recovery=[low,high].flatMap(from=>Array.from({length:5},(_,i)=>{
  const t=(i+1)/6,pose={};
  const lerp=(a,b)=>a+(b-a)*t;
  for(const k of Object.keys(rest))pose[k]=Array.isArray(rest[k])?rest[k].map((v,j)=>lerp(from[k][j],v)):lerp(from[k],rest[k]);
  pose.lift=5*Math.sin(Math.PI*t);
  return actor(pose).ctx.rows();
 }));
 png('return',recovery[0].map((_,y)=>recovery.map(g=>g[y]).join('')));
 const read=f=>readFileSync(new URL(f,import.meta.url),'utf8');
 const fx=JSON.parse(read('spark/spark-effects.json'));
 const assets=[...meta.layers.map(f=>out+f),out+'guard.png',new URL('spark/'+fx.image,import.meta.url),out+'return.png'].map(f=>'data:image/png;base64,'+readFileSync(f).toString('base64'));
 const notice=read('spark/LICENSE-PixelFX.txt')+'\n'+read('spark/NOTICE-PixelFX.txt');
 writeFileSync(out+'practice.html',read('practice.html').replace('/*PACK*/',()=>JSON.stringify({assets,meta,fx,notice})));
}
