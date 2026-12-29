import {candidates as drafts,views,lockedParts} from './study.mjs';
import {roundedStone,fused} from '../../tools/stone-shapes.mjs';
export {views,lockedParts};
export const minOverlap=.83;
export const maxDraftOverlap=.72;
const original=drafts[0].model;
const {materials,camera}=structuredClone(original);
materials.stone={base:'#7b897d',rim:'#e9e9bf',roughness:.92,pattern:'chiseled_stone',pattern_scale:6,specular_gain:.08};
materials.basalt={base:'#354f4c',rim:'#92c4b4',roughness:.92,pattern:'stone_grain',pattern_scale:5,specular_gain:.08};
materials.clay={base:'#5f6252',rim:'#cac69c',roughness:.9,pattern:'chiseled_stone',pattern_scale:6,specular_gain:.09};
const rock=(at,radii,mat='stone',rot_deg=[0,0,0])=>({type:'ellipsoid',at,radii,mat,rot_deg});
const rod=(a,b,ra,rb,mat='basalt')=>({type:'tapered_capsule',a,b,ra,rb,mat});
const ring=(at,major_r,minor_r,mat='gold',rot_deg=[0,0,0])=>({type:'torus',at,major_r,minor_r,mat,rot_deg});
const gem=(at,size,mat='glow')=>({type:'octahedron',at,size,mat});
const stone=(at,radii,mat,seed,tilt)=>roundedStone(at,radii,mat,{seed,tilt,wear:.23});
const arc=(a,r,z)=>[r*Math.sin(a),1.88+r*Math.cos(a),z];
const arch=[],body=[],legs=[],arms=[];
const archSpine=[];
for(let i=-7;i<7;i++){
 const a=i*Math.PI/14,b=(i+1)*Math.PI/14;
 const r=.157+.03*Math.sin(1.25*i+1);
 archSpine.push(rod(arc(a,1.11,-.23),arc(b,1.11,-.23),r,.157+.03*Math.sin(1.25*i+2.25),'clay'));
}
arch.push(fused(archSpine,.035));
for(const i of [-5,-2,0,3,5]){
 const a=i*Math.PI/12;
 arch.push(stone(arc(a,1.124,-.23),[.235,.197,.32],i===0?'stone':'clay',i+8,[0,0,-i*15]));
}
for(const s of [-1,1]){
 const z=s<0?.52:-.12;
 arch.push(stone([s*1.07,1.69,-.23],[.23,.34,.35],'clay',10+s,[0,0,s*9]));
 const ankle=[s*.62,.29,z],knee=[s*.63,.58,z+.07];
 legs.push(fused([rod([s*.48,1.02,-.04],knee,.31,.242),rod(knee,ankle,.236,.18),
  rock([s*.7,.184,z+.16],[.307,.184,.408],'clay',[0,s*13,0])],.115));
 for(let j=-1;j<=1;j++){
  const px=s*.71+.154*j;
  legs.push(rod([px,.167,z+.342],[px+s*.035,.097,z+.557-.04*j*j],.115,.096,'stone'));
 }
 const shoulder=[s*1.03,1.43,.03],elbow=[s*1.35,1.01,s<0?.07:.37];
 const wrist=[s*1.43,s<0?.57:.95,s<0?.32:.77];
 const hand=[s*1.47,s<0?.33:.744,s<0?.465:.939];
 arms.push(fused([rod(shoulder,elbow,.28,.204),rod(elbow,wrist,.214,.19),
  rock(wrist,[.246,.286,.252],'basalt',[22,0,-s*13]),
  rock(hand,[.32,.271,.313],'basalt',[0,s*17,-s*12])],.135));
 arms.push(stone(shoulder,[.435,.35,.488],'stone',s+6,[9,0,-s*23]),
  stone([s*1.40,wrist[1]+.084,wrist[2]+.007],[.293,.308,.293],'clay',s+16,[19,0,-s*14]));
 for(let j=-1;j<=1;j++){
  const px=hand[0]+j*.162;
  const a=[px,hand[1]+.05-j*s*.032,hand[2]+.161],b=[px+s*.016,hand[1]-.098-j*s*.036,hand[2]+.314-.045*j*j];
  const c=[px-s*.019,hand[1]-.24+.047*j*j,hand[2]+.191-.056*j*j];
  arms.push(fused([rod(a,b,.125,.112,'clay'),rod(b,c,.11,.09,'clay')],.069));
 }
 arms.push(rod([hand[0]-s*.21,hand[1]-.04,hand[2]+.08],[hand[0]-s*.27,hand[1]-.17,hand[2]+.2],.136,.098,'clay'));
}
body.push(fused([rock([0,1.085,-.045],[1.074,.478,.654],'basalt'),
 rock([0,.866,-.13],[.61,.385,.512],'basalt'),rock([0,1.18,.439],[.595,.382,.384],'clay',[14,0,0])],.17),
 rock([0,1.16,.735],[.476,.243,.26],'dark',[0,0,-4]),
 rock([0,1.365,.678],[.534,.209,.282],'stone',[12,0,-4]));
for(const s of [-1,1])body.push(rock([s*.18,1.21,.98],[.145,.047,.05],'glow',[0,s*15,s*14]));
body.push(...original.parts.find(p=>p.id==='body').children.slice(-4));
const bell={...original,materials,camera,parts:[{id:'arch',children:arch},{id:'body',children:body},{id:'legs',children:legs},{id:'arms',children:arms}]};
export const candidates=[{...drafts[0],model:bell},...drafts.slice(1)];
export function refine(model,id){
 if(id!=='bell')throw Error('select bell');
 const add=(id,children)=>model.parts.push({id,children});
 const trim=[];
 const moss=[];
 for(const s of [-1,1]){
  for(let j=0;j<5;j++){
   const a=s*(.69+j*.11);
   const base=arc(a,1.263,-.16);
   moss.push(rock(base,[.14,.06,.14],'moss',[0,0,-a*180/Math.PI]));
   if(j%3!==0)continue;
   const [x,y]=base;
   const tip=[x-s*.071,y-.295,.063];
   moss.push(rod(base,tip,.021,.013,'moss'));
   for(let k=0;k<3;k++){
    const p=[x-s*.021*k,y-.1*k,.03+.014*k];
    moss.push(rod(p,[p[0]+.055*(-1)**k,p[1]-.113,p[2]+.06],.055,.005,'moss'));
   }
  }
 }
 add('moss',moss);
 for(const s of [-1,1]){
  const curve=[];
  for(let i=0;i<10;i++){
   const a=s*i*Math.PI/20,b=s*(i+1)*Math.PI/20;
   curve.push(rod(arc(a,1.015,-.038),arc(b,1.015,-.038),.034,.034,'gold'));
  }
  trim.push(fused(curve,.017));
  for(const k of [1,4]){
   const a=s*k*Math.PI/12;
   trim.push(ring(arc(a,1.12,-.23),.197,.026,'gold',[0,0,-s*k*15]));
  }

  trim.push(stone([s*.307,1.354,.909],[.278,.102,.131],'stone',s+4,[6,0,s*20]),
   rock([s*.349,1.098,.905],[.104,.184,.082],'clay',[10,0,s*24]));
  const z=s<0?.52:-.12;
  trim.push(stone([s*.656,.579,z+.203],[.23,.246,.195],'clay',s+12,[10,0,s*17]));
  const wrist=[s*1.43,s<0?.57:.95,s<0?.32:.77];
  trim.push(ring([wrist[0],wrist[1]-.076,wrist[2]+.074],.291,.046,'jade',[26,0,-s*11]),
   ring([wrist[0],wrist[1]-.148,wrist[2]+.112],.275,.026,'gold',[26,0,-s*11]));
 }
 trim.push(gem([0,1.414,1.015],.143,'gold'),gem([0,1.42,1.126],.068,'jade'),
  stone([0,1.005,.899],[.33,.11,.135],'clay',21,[7,0,-5]),
  ring([0,3,-.23],.22,.031,'gold',[90,0,0]),gem([0,3,.104],.166,'jade'));
 add('inlay',trim);
 const bellTrim=[ring([0,2.03,-.13],.303,.024),ring([0,2.101,-.13],.278,.017),
  ring([0,2.381,-.13],.18,.026),ring([0,2.492,-.13],.087,.032,'gold',[90,0,0])];
 for(let i=0;i<10;i++){
  const a=i*Math.PI/5;
  const point=(r,y)=>[r*Math.sin(a),y,r*Math.cos(a)-.13];
  bellTrim.push(rod(point(.294,2.046),point(.19,2.38),.016,.013,'gold'));
  if(i%2===0)bellTrim.push(gem(point(.244,2.221),.088,'glow'));
 }
 add('chime',bellTrim);
 return model;
}
