const materials={
 basalt:{base:'#39485c',rim:'#98c1d6',roughness:.86,specular_gain:.15,pattern:'marble_vein',pattern_scale:2.5},
 slate:{base:'#647585',rim:'#c2e5eb',roughness:.72,specular_gain:.12},
 dark:{base:'#192538',rim:'#506d87',roughness:.8},
 gold:{base:'#bd7940',rim:'#ffdf92',metallic:.48,specular_gain:.28},
 core:{base:'#ffa540',emissive:[1,.28,.025],rim:'#ffe9a6'},
 heat:{base:'#fff6bf',emissive:[1,.86,.37],rim:'#fff8c5'}
};
const box=(at,size,mat='basalt',rot_deg=[0,0,0],rad=.04)=>({type:'box',at,size,mat,rot_deg,rad});
const rock=(at,size,top,mat='basalt',rot_deg=[0,0,0])=>({type:'roof',at,size,top,mat,rot_deg});
const limb=(a,b,ra,rb,mat='dark')=>({type:'tapered_capsule',a,b,ra,rb,mat});
const group=(id,children)=>({id,children});
export const views=[27,83];
export const minOverlap=.84;
const camera={target:[0,1.22,.14],ortho_height:3.88,elevation_deg:16};
const poses=[
 {id:'maul',brief:'双拳落地，低头蓄力',chest:[0,1.29,.14],head:[0,1.53,.56],hip:[0,.74,0],
  feet:[[-.45,.14,.22],[.48,.14,-.14]],arms:[[-.82,1.34,.1,-1.03,.79,.4,-1.03,.34,.63],[.82,1.34,.1,1.03,.79,.4,1.03,.34,.63]]},
 {id:'vault',brief:'背负拱门，直立守卫',chest:[0,1.52,0],head:[0,1.86,.36],hip:[0,.86,0],
  feet:[[-.4,.14,.05],[.4,.14,-.05]],arms:[[-.63,1.62,0,-.92,1.12,.05,-.85,.69,.18],[.63,1.62,0,.92,1.12,.05,.85,.69,.18]]},
 {id:'ram',brief:'单臂撑地，斜肩破阵',chest:[0,1.26,.26],head:[-.19,1.28,.93],hip:[0,.68,-.27],
  feet:[[-.48,.14,-.8],[.62,.14,.17]],arms:[[-.78,1.38,.12,-1.16,.86,.15,-1.24,.36,.44],[.69,1.36,.32,1.02,1.02,.66,.93,.91,1.15]]}
];
function build(p){
 const {id,head,hip,chest}=p;
 const [x,y,z]=chest;
 const parts=[group('body',[
  limb(hip,chest,.31,.37),box(hip,[.84,.38,.62],'dark'),
  rock([x,y,z],[1.32,.85,.98],[1.14,.95],'basalt',[id==='ram'?24:0,0,0]),
  box(head,[.62,.48,.61],'dark',[10,0,0],.08)
 ])];
 for(const [index,s] of [-1,1].entries()){
  const foot=p.feet[index],joint=[s*.32,hip[1],hip[2]],knee=[s*.48,.51,foot[2]+.23];
  parts.push(group('leg'+index,[limb(joint,knee,.22,.19),limb(knee,foot,.19,.13),
   box(foot,[.49,.28,.72],'basalt',[0,s*12,0]),box(knee,[.45,.43,.48],'slate',[12,0,0])]));
  const arm=p.arms[index],shoulder=arm.slice(0,3),elbow=arm.slice(3,6),hand=arm.slice(6);
  const large=id==='maul'||id==='ram'&&index===0;
  const scale=large?1.25:.83;
  parts.push(group('arm'+index,[limb(shoulder,elbow,.24,.21),limb(elbow,hand,.21,.19),
   rock(shoulder,[.76,.62,.82],[.57,.51],'slate',[0,0,-s*19]),
   box(hand,[.57*scale,.54*scale,.62*scale],'basalt',[0,s*9,s*4],.07)]));
 }
 const signature=[];
 if(id==='vault'){
  for(let i=-4;i<=4;i++){
   const a=i*Math.PI/9;
   signature.push(box([.88*Math.sin(a),1.65+.88*Math.cos(a),-.32],[.39,.37,.46],'slate',[0,0,-i*20]));
  }
  signature.push(rock([0,2.63,-.32],[.5,.4,.5],[.22,.24],'basalt'));
 }else if(id==='ram'){
  for(const s of [-1,1]){
   signature.push(rock([s*.57,1.78,-.25],[.45,1.4,.54],[.06,.08],'slate',[-48,0,-s*35]));
  }
  signature.push(rock([.79,1.49,.82],[.67,1.38,.64],[.13,.12],'basalt',[59,0,-19]));
 }else{
  for(const s of [-1,1])signature.push(rock([s*.75,1.65,.02],[.46,.62,.58],[.14,.23],'slate',[-15,0,-s*45]));
 }
 parts.push(group('signature',signature));
 return {name:'golem_'+id,category:'monster',materials,camera,parts,anchors:{foot:[0,0,0],head,impact:p.arms[1].slice(6)}};
}
export const candidates=poses.map(p=>({id:p.id,brief:p.brief,model:build(p)}));
export const lockedParts=['arm0','arm1','leg0','leg1','body','signature'];

export function refine(model,id){
 if(id!=='ram')throw Error('The sculpt pass requires the selected ram outline');
 const detail=(name,items)=>model.parts.push(group(name,items));
 const face=[
  box([-.19,1.28,1.35],[.55,.126,.048],'core',[0,0,0],.018),
  box([-.19,1.288,1.382],[.51,.035,.023],'heat',[0,0,0],.009),
  rock([-.19,1.12,1.16],[.34,.22,.33],[.51/2,.2],'slate',[180,0,0]),
  box([-.19,1.19,1.32],[.55,.094,.12],'basalt',[0,0,0],.022),
  rock([-.19,1.43,1.17],[.71,.24,.4],[.48,.24],'basalt',[-12,0,0]),
  rock([-.19,1.55,1.08],[.46,.19,.54],[.17,.28],'slate',[-18,0,0]),
  box([-.19,1.36,1.405],[.08,.23,.07],'gold',[0,0,0],.012)
 ];
 for(const s of [-1,1]){
  face.push(box([-.19+s*.165,1.398,1.379],[.31,.12,.1],'slate',[0,0,s*13],.016),
   box([-.19+s*.26,1.18,1.265],[.12,.27,.19],'basalt',[0,0,s*21],.025),
   box([-.19+s*.16,1.093,1.32],[.06,.095,.076],'gold',[0,0,s*13],.01));
 }
 for(const s of [-1,1]){
  face.push(box([-.19+s*.142,1.29,1.397],[.21,.047,.047],'heat',[0,0,s*10],.012));
 }
 detail('visor',face);
 const chest=[];
 for(const s of [-1,1]){
  chest.push(rock([s*.37,1.04,.69],[.49,.58,.34],[.32,.22],'slate',[13,0,s*22]),
   box([s*.34,.89,.73],[.41,.095,.15],'gold',[13,0,s*22],.012),
   rock([s*.3,.79,.56],[.4,.38,.36],[.29,.26],'basalt',[12,0,s*24]));
 }
 chest.push(box([0,.965,.811],[.3,.31,.12],'gold',[0,0,45],.02),
  box([0,.97,.889],[.22,.22,.055],'core',[0,0,45],.018),
  box([0,.97,.921],[.118,.118,.03],'heat',[0,0,45],.009));
 detail('breastplate',chest);
 const fist=[];
 for(let i=0;i<4;i++){
  const x=-1.52+i*.18;
  fist.push(box([x,.285,.803],[.16,.46,.21],'basalt',[0,0,-5],.035),
   rock([x,.48,.83],[.17,.22,.21],[.11,.12],'slate',[-14,0,0]));
  if(i<3)fist.push(box([x+.09,.35,.824],[.022,.34,.13],'core',[0,0,-5],.005));
 }
 fist.push(box([-1.19,.635,.49],[.81,.16,.73],'dark',[0,-9,0],.04),
  box([-1.19,.72,.45],[.82,.077,.74],'gold',[0,-9,0],.022),
  box([-1.19,.77,.45],[.75,.06,.68],'basalt',[0,-9,0],.016),
  box([-.885,.36,.692],[.225,.29,.32],'slate',[12,0,22],.046));
 for(let i=0;i<4;i++){
  const x=-1.52+i*.18;
  fist.push(box([x,.181,.905],[.136,.083,.065],'slate',[0,0,-5],.012));
 }
 detail('gauntlet',fist);
 const armor=[];
 for(const s of [-1,1]){
  const x=s*(s<0?.78:.69),y=s<0?1.38:1.36,z=s<0?.12:.32;
  armor.push(rock([x,y+.22,z],[.74,.35,.82],[.49,.58],'basalt',[0,0,-s*19]),
   box([x,y+.075,z+.36],[.61,.09,.148],'gold',[0,0,-s*19],.024),
   rock([x+s*.05,y+.28,z+.26],[.55,.22,.38],[.31,.25],'slate',[12,0,-s*19]));
  for(let j=0;j<3;j++){
   armor.push(box([x+s*.35,y+.12-j*.17,z+.16],[.16,.23,.58],j===1?'basalt':'slate',[0,0,s*14],.028));
  }
  const fx=s<0?-.48:.62,fz=s<0?-.8:.17;
  for(let i=-1;i<=1;i++)armor.push(rock([fx+.14*i,.14,fz+.33],[.14,.22,.27],[.11,.11],'slate',[0,s*12,0]));
  armor.push(box([s*.48,.535,fz+.43],[.38,.31,.19],'basalt',[16,0,s*10],.03));
 }
 detail('armor',armor);
 const ram=[
  rock([.83,1.56,.94],[.62,.095,.62],[.57,.56],'gold',[59,0,-19]),
  rock([.91,1.683,1.153],[.43,.095,.43],[.36,.36],'gold',[59,0,-19]),
  rock([.99,1.808,1.36],[.33,.32,.33],[.064,.064],'core',[59,0,-19]),
  box([.93,.91,1.39],[.51,.43,.166],'slate',[0,9,4],.041)
 ];
 for(let i=-1;i<=1;i++){
  ram.push(box([.93+i*.157,.93,1.47],[.145,.34,.137],'basalt',[0,9,4],.025));
 }
 for(const s of [-1,1]){
  const x=s*.57;
  ram.push(rock([x+s*.17,2.02,-.56],[.345,.092,.38],[.32,.35],'gold',[-48,0,-s*35]),
   rock([x+s*.22,2.103,-.655],[.28,.22,.32],[.20,.22],'basalt',[-48,0,-s*35]),
   rock([x+s*.29,2.227,-.796],[.205,.25,.23],[.064,.054],'slate',[-48,0,-s*35]));
 }
 detail('ram_head',ram);
 const ridges=[];
 for(let i=0;i<3;i++){
  ridges.push(rock([0,1.69-i*.105,-.04-i*.24],[.57-i*.08,.22,.39],[.34-i*.06,.18],'slate',[-15,0,0]));
 }
 for(const s of [-1,1]){
  ridges.push(rock([s*.29,1.71,.08],[.31,.21,.62],[.21,.42],'slate',[22,0,-s*12]),
    box([s*.31,1.80,.12],[.075,.06,.42],'gold',[22,0,-s*12],.009));
 }
 detail('back_plates',ridges);
 return model;
}
