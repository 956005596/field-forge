// FF scene helpers. Radii are half extents, cuts are measured in normalized space.
export function roundedStone(at,radii,mat,{tilt=[0,0,0],seed=1,wear=.12}={}){
 if(radii.length!==3||radii.some(r=>!Number.isFinite(r)||r<=0)||!Number.isFinite(seed)||!Number.isFinite(wear)||wear<0||wear>.28)throw Error('invalid stone');
 const children=[{type:'ellipsoid',radii,mat}];
 const phase=seed*2.39996;
 const [x,y,z]=radii;
 const d=Math.min(x,y,z);
 // Clip the exposed surfaces with angled planes, leaving the larger form curved.
 const angle=phase*180/Math.PI;
 for(let i=0;i<5;i++){
  const a=angle+72*i;
  const pitch=[29,-33,14,-17,51][i];
  const t=a*Math.PI/180,p=pitch*Math.PI/180;
  const n=[Math.sin(t)*Math.cos(p),Math.sin(p),Math.cos(t)*Math.cos(p)];
  const h=Math.hypot(n[0]*x,n[1]*y,n[2]*z);
  const side=Math.max(x,y,z)*3;
  const distance=h*(1-wear*(.64+.32*Math.sin(seed+i)))+side/2;
  children.push({type:'box',at:n.map(v=>v*distance),size:[side,side,side],
   rot_deg:[-pitch,a,0],mat,op:'ssub',k:d*.12});
 }
 return {at,rot_deg:tilt,children};
}
export function fused(nodes,k){
 if(!nodes.length||!Number.isFinite(k)||k<=0)throw Error('invalid blend');
 return {children:nodes.map((node,i)=>i?{...node,op:'smin',k}:node)};
}
