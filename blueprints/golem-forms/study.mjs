const materials={
 stone:{base:'#878578',rim:'#e6d5a9',roughness:.92,specular_gain:.08,pattern:'chiseled_stone',pattern_scale:5},
 clay:{base:'#665b4d',rim:'#ccb487',roughness:.88,pattern:'stone_grain',pattern_scale:6},
 basalt:{base:'#303b38',rim:'#78938b',roughness:.9,pattern:'chiseled_stone',pattern_scale:6},
 jade:{base:'#25746b',rim:'#88dfbf',roughness:.68,metallic:.28,pattern:'hammered_metal'},
 gold:{base:'#b68142',rim:'#ffe9a7',metallic:.52,roughness:.44,pattern:'hammered_metal'},
 dark:{base:'#16272b',rim:'#456865',roughness:.87},
 moss:{base:'#597334',rim:'#becf67',roughness:.96},
 glow:{base:'#ffd071',rim:'#fff8cb',emissive:[.89,.45,.096]},
 fire:{base:'#c95a35',rim:'#ffab5a',emissive:[.38,.068,.013]}
};
export const views=[24,79];
export const minOverlap=.82;
export const maxDraftOverlap=.72;
const camera={target:[0,1.53,.08],ortho_height:4.25,elevation_deg:13};
const group=(id,children)=>({id,children});
const box=(at,size,mat='stone',rot_deg=[0,0,0],rad=.033)=>({type:'box',at,size,mat,rot_deg,rad});
const roof=(at,size,top,mat='stone',rot_deg=[0,0,0])=>({type:'roof',at,size,top,mat,rot_deg});
const rock=(at,radii,mat='clay',rot_deg=[0,0,0])=>({type:'ellipsoid',at,radii,mat,rot_deg});
const rod=(a,b,ra,rb,mat='basalt')=>({type:'tapered_capsule',a,b,ra,rb,mat});
const ring=(at,major_r,minor_r,mat='gold',rot_deg=[0,0,0])=>({type:'torus',at,major_r,minor_r,mat,rot_deg});
const cone=(at,height,r_base,r_tip,mat='jade')=>({type:'cone',at,height,r_base,r_tip,mat});
const gem=(at,size,mat='glow')=>({type:'octahedron',at,size,mat});
const model=(id,brief,parts,anchors)=>({id,brief,model:{name:'golem_'+id,category:'monster',materials,camera,parts,anchors}});
const polar=(a,r,y,z=0)=>[Math.sin(a)*r,y+Math.cos(a)*r,z];

function bell(){
 const arch=[],legs=[],body=[],arms=[];
 for(let i=-5;i<=5;i++){
  const a=i*Math.PI/12;
  arch.push(roof(polar(a,1.12,1.88,-.23),[.29,.36,.58],[.26,.49],i%2?'clay':'stone',[0,0,-i*15]));
 }
 for(const s of [-1,1]){
  arch.push(box([s*1.1,1.72,-.23],[.38,.53,.58],'clay',[0,0,s*5]));
  const z=s<0?.56:-.08;
  legs.push(rod([s*.48,.97,0],[s*.64,.57,z],.29,.21),
   roof([s*.65,.44,z],[.53,.61,.63],[.39,.48],'basalt',[0,0,-s*12]),
   box([s*.73,.17,z+.11],[.61,.34,.81],'clay',[0,s*12,0],.08));
  for(let i=-1;i<=1;i++)legs.push(box([s*.73+.17*i,.122,z+.46],[.177,.237,.35],'stone',[0,s*12,0],.034));
  const shoulder=[s*1.06,1.44,.02],elbow=[s*1.39,1.04,s<0?.12:.51];
  const hand=[s*1.49,s<0?.35:.85,s<0?.44:.92];
  arms.push(rod(shoulder,elbow,.31,.24),rod(elbow,hand,.25,.22),
   box(shoulder,[.701,.561,.8],'basalt',[0,0,-s*14],.088),
   roof([s*1.4,hand[1]+.24,hand[2]-.06],[.52,.63,.56],[.36,.42],'clay',[12,0,-s*5]),
   box(hand,[.645,.57,.68],'basalt',[0,s*9,0],.085));
  for(let k=-1;k<=1;k++)arms.push(rod([hand[0]+k*.174,hand[1],hand[2]+.20],[hand[0]+k*.18,hand[1]-.26,hand[2]+.16],.106,.085,'stone'));
 }
 body.push(roof([0,1.057,-.066],[1.63,.98,.91],[1.56,.775],'basalt',[0,0,180]),
  roof([0,1.07,.29],[1.24,.55,.63],[.9,.46],'clay',[0,0,180]),
  box([0,1.17,.59],[.78,.42,.46],'dark',[0,0,0],.1),
  box([0,1.23,.83],[.62,.085,.045],'glow'),
  rod([0,2.86,-.13],[0,2.46,-.13],.061,.061,'gold'),
  cone([0,1.92,-.13],.55,.34,.15),ring([0,1.92,-.13],.33,.043),
  rock([0,1.865,-.13],[.078,.086,.078],'gold'));
 return model('bell','古钟悬在空心拱顶下，前臂着地，行走时撞钟',[
  group('arch',arch),group('legs',legs),group('body',body),group('arms',arms)
 ],{foot:[0,0,0],face:[0,1.23,.85],bell:[0,2.05,-.13]});
}
function spiral(){
 const shell=[],base=[];
 let prev;
 for(let j=0;j<38;j++){
  const a=j*.22,r=.1+j*.036;
  const p=[-.32+r*Math.cos(a),1.42+r*Math.sin(a),0];
  if(prev)shell.push(rod(prev,p,.09+j*.008,.1+j*.008,j%5===0?'fire':'basalt'));
  if(j>16&&j%3===0){
   const tip=[p[0]+.57*Math.cos(a),p[1]+.57*Math.sin(a),.08];
   shell.push(rod(p,tip,.23,.032,'clay'));
  }
  prev=p;
 }
 for(const s of [-1,1]){
  base.push(rod([.67,.75,s*.26],[1.35,.63,s*.56],.32,.22),
   rod([1.21,.75,s*.55],[1.58,1.09,s*.79],.18,.043,'clay'),
   rock([1.58,1.09,s*.79],[.12,.11,.12],'glow'));
 }
 base.push(rock([-.23,.48,0],[1.55,.44,.68],'clay'),rock([.91,.68,0],[.56,.41,.57],'basalt'));
 return model('spiral','背负熔岩螺壳的巨兽，贴地碾过敌人',[group('shell',shell),group('body',base)],{foot:[0,0,0]});
}
function eclipse(){
 const stones=[],claws=[];
 for(const s of [-1,1]){
  for(let i=0;i<6;i++){
   const a=s*(.46+i*.39);
   stones.push(roof(polar(a,1.18,1.68),[.55,.45,.53],[.21,.31],i%2?'clay':'basalt',[0,0,-a*180/Math.PI]));
  }
  stones.push(rod([s*.54,2.67,0],[s*.34,3.15,-.22],.23,.024,'clay'));
  const wrist=[s*1.42,.79,.3];
  claws.push(ring([s*1.42,1.057,.31],.26,.05,'gold'));
  claws.push(rock(wrist,[.31,.28,.33],'stone'));
  for(let j=-1;j<=1;j++){
   const p=[s*(1.42+j*.22),.71,.46];
   claws.push(rod(p,[s*(1.43+j*.19),.36,.5],.13,.065,'basalt'),
    rod([s*(1.43+j*.19),.36,.5],[s*(1.14+j*.19),.19,.62],.065,.01,'gold'));
  }
 }
 return model('eclipse','悬空的独眼和两只分离的石爪，环绕光核旋转',[
  group('orbit',stones),group('eye',[rock([0,1.62,0],[.53,.55,.48],'gold'),gem([0,1.62,.31],.43)]),group('claws',claws)
 ],{foot:[0,0,0]});
}
export const candidates=[bell(),spiral(),eclipse()];
export const lockedParts=['arch','body','legs','arms'];

export function refine(model,id){
 if(id!=='bell')throw Error('The detail pass is for the bell keeper');
 const add=(name,nodes)=>model.parts.push(group(name,nodes));
 const masonry=[],metal=[],leaves=[];
 for(let i=-5;i<=5;i++){
  const a=i*Math.PI/12,rot=[0,0,-i*15];
  const base=polar(a,1.12,1.88,.07);
  masonry.push(roof(base,[.28,.32,.095],[.23,.067],i%2?'stone':'clay',rot));
  if(i!==0){
   metal.push(box(polar(a,1.008,1.88,.127),[.207,.046,.048],'gold',rot,.008),
    box(polar(a,1.206,1.88,.133),[.235,.044,.047],'basalt',rot,.007));
   if(i%2===0)metal.push(gem(polar(a,1.114,1.88,.137),.066,'jade'));
   else metal.push(box(polar(a,1.117,1.88,.14),[.045,.14,.04],'gold',rot,.007));
  }
 }
 masonry.push(roof([0,3.04,-.17],[.42,.46,.71],[.27,.54],'stone'),
  box([0,3.07,.198],[.315,.325,.078],'basalt',[0,0,45],.021));
 metal.push(gem([0,3.08,.259],.21,'gold'),gem([0,3.08,.367],.12,'glow'));
 for(const s of [-1,1]){
  const x=s*1.09;
  masonry.push(box([x,1.81,-.21],[.52,.12,.72],'basalt',[0,0,s*3]),
   box([x,1.89,-.21],[.51,.06,.71],'gold',[0,0,s*3],.011),
   roof([x,1.63,.1],[.32,.41,.17],[.25,.11],'stone',[0,0,s*4]));
  metal.push(box([x,1.64,.21],[.085,.31,.048],'gold',[0,0,s*4],.016));
 }
 add('masonry',masonry);
 add('inlay',metal);
 const bell=[cone([0,1.925,-.13],.108,.37,.319,'gold'),
  ring([0,2.06,-.13],.295,.018), ring([0,2.097,-.13],.282,.016),
  ring([0,2.394,-.13],.176,.029),ring([0,2.451,-.13],.14,.017),
  ring([0,2.56,-.13],.079,.026,'gold',[90,0,0]),ring([0,2.706,-.13],.079,.026,'gold',[90,90,0]),
  ring([0,1.868,-.13],.078,.02,'glow')];
 for(let i=0;i<12;i++){
  const a=i*Math.PI/6;
  const point=(r,y)=>[r*Math.sin(a),y,r*Math.cos(a)-.13];
  bell.push(rod(point(.285,2.11),point(.193,2.388),.015,.015,'gold'));
  if(i%2===0)bell.push(gem(point(.248,2.25),.066,'glow'));
 }
 add('bell_detail',bell);
 const mask=[
  roof([0,1.39,.68],[.95,.21,.57],[.76,.38],'stone',[-12,0,0]),
  box([0,1.21,.845],[.79,.24,.13],'dark',[0,0,0],.04),
  box([0,1.182,.917],[.56,.037,.039],'jade',[0,0,0],.01),
  box([0,1.309,.926],[.84,.063,.099],'gold',[0,0,0],.013),
  roof([0,.983,.749],[.59,.24,.42],[.42,.29],'stone',[180,0,0]),
  box([0,1.075,.908],[.51,.072,.104],'jade',[0,0,0],.018)
 ];
 for(const s of [-1,1]){
  mask.push(box([s*.17,1.232,.93],[.226,.067,.051],'glow',[0,0,s*9],.012),roof([s*.397,1.153,.82],[.195,.41,.3],[.16,.22],'clay',[0,0,s*16]),
   box([s*.202,1.322,.95],[.41,.1,.14],'stone',[0,0,s*8],.019),
   box([s*.27,1.06,.946],[.068,.17,.104],'gold',[0,0,s*13],.018));
 }
 mask.push(gem([0,1.457,.931],.137,'gold'),gem([0,1.457,1.04],.067,'jade'));
 add('mask',mask);
 const plates=[];
 for(const s of [-1,1]){
  const z=s<0?.44:.92,y=s<0?.35:.85,x=s*1.49;
  plates.push(roof([s*1.09,1.508,.025],[.78,.37,.88],[.65,.76],'clay',[0,0,-s*17]),
   box([s*1.09,1.5,.414],[.6,.13,.17],'gold',[0,0,-s*17],.021),
   roof([s*1.08,1.725,.064],[.67,.21,.79],[.45,.564],'stone',[0,0,-s*17]),
   box([s*1.425,y+.46,z-.039],[.526,.096,.583],'gold',[9,0,-s*7],.023),
   box([s*1.45,y+.346,z-.002],[.604,.099,.659],'jade',[9,0,-s*7],.023),
   roof([x,y+.042,z+.23],[.645,.47,.334],[.535,.25],'clay',[0,s*9,0]));
  for(let i=-1;i<=1;i++){
   const px=x+.17*i;
   plates.push(box([px,y-.11,z+.396],[.158,.211,.176],'stone',[0,s*9,0],.028),
    box([px,y-.262,z+.326],[.158,.176,.188],'clay',[11,s*9,0],.023));
  }
  plates.push(roof([s*1.36,1.04,z*.58],[.556,.34,.56],[.37,.37],'basalt',[6,0,s*14]),
    box([s*1.36,1.057,z*.58+.25],[.395,.09,.11],'stone',[6,0,s*14],.016));
  plates.push(roof([s*.604,1.515,-.043],[.43,.25,.75],[.34,.62],'clay',[5,0,-s*12]),
   box([s*.531,1.614,.008],[.106,.083,.601],'gold',[5,0,-s*12],.016));
  const footZ=s<0?.56:-.08;
  plates.push(roof([s*.685,.412,footZ+.245],[.526,.34,.31],[.43,.19],'stone',[18,s*12,0]),
   box([s*.665,.569,footZ+.096],[.431,.076,.485],'gold',[0,0,-s*10],.026));
  for(let i=-1;i<=1;i++)plates.push(box([s*.73+.17*i,.145,footZ+.597],[.149,.116,.117],'clay',[0,s*12,0],.019));
 }
 plates.push(roof([0,1.505,.085],[.7,.148,.67],[.6,.57],'stone',[8,0,0]),
  box([0,1.579,.12],[.405,.055,.438],'jade',[8,0,0],.026),
  box([0,1.61,.138],[.23,.03,.22],'gold',[8,0,0],.013));
 add('plates',plates);
 // Ivy follows the stone surfaces in uneven clusters.
 for(const [side,start,count] of [[-1,.52,9],[1,.92,6]]){
  for(let j=0;j<count;j++){
   const a=side*(start+j*.087),length=.1+.11*Math.sin(2.7*j+.3)**2;
   const base=polar(a,1.286,1.88,.013);
   leaves.push(rock(base,[.16,.048,.141],'moss',[0,0,-a*180/Math.PI]));
   if(j%4!==1)continue;
   let last=base;
   for(let k=1;k<=6;k++){
    const p=[base[0]+.062*Math.sin(k*.8),base[1]-k*length*.48,.202];
    leaves.push(rod(last,p,.019,.014,'moss'),roof([p[0]+.035*(-1)**k,p[1],p[2]],[.095,.118,.055],[.012,.02],'moss',[0,0,148*(-1)**k]));
    last=p;
   }
  }
 }
 add('ivy',leaves);
 return model;
}
