// A joint's rest position is in model space. All motion is relative to its parent.
// Local rotations are in radians. Bone transforms never scale their children.
const {cos,sin,atan2,hypot,max,min}=Math;
export const rotate=([x,y],a)=>[x*cos(a)-y*sin(a),x*sin(a)+y*cos(a)];
const add=([x,y],[u,v])=>[x+u,y+v];
const sub=([x,y],[u,v])=>[x-u,y-v];
const angle=([x,y])=>atan2(y,x);
export function rig2d(definitions){
 const bind={},world={},local={};
 for(const [name,parent,position] of definitions){
  if(bind[name]||parent&&!bind[parent])throw Error('invalid bone order: '+name);
  const offset=parent?sub(position,bind[parent].position):position;
  bind[name]={parent,position,offset};
  local[name]={offset,angle:0};
 }
 function update(){
  for(const name of Object.keys(bind)){
   const {parent}=bind[name],{offset,angle}=local[name];
   const p=world[parent];
   world[name]=p?{position:add(p.position,rotate(offset,p.angle)),angle:p.angle+angle}:{position:offset,angle};
  }
 }
 function set(name,rotation,offset=bind[name].offset){
  local[name]={offset,angle:rotation};
  update();
 }
 function point(name,rest){
  return add(world[name].position,rotate(sub(rest,bind[name].position),world[name].angle));
 }
 // Two-bone IK. Project out-of-reach targets onto the reachable annulus.
 function reach(upper,lower,end,target,side){
  const source=world[upper].position;
  const delta=sub(target,source);
  const a=hypot(...bind[lower].offset),b=hypot(...bind[end].offset);
  const d=max(Math.abs(a-b)+.001,min(a+b-.001,hypot(...delta)));
  const theta=angle(delta);
  const first=theta+side*Math.acos((d*d+a*a-b*b)/(2*d*a));
  const parent=world[bind[upper].parent];
  set(upper,first-angle(bind[lower].offset)-(parent?.angle??0));
  const goal=add(source,rotate([d,0],theta));
  const second=angle(sub(goal,world[lower].position));
  set(lower,second-angle(bind[end].offset)-world[upper].angle);
 }
 update();
 return {bind,local,world,set,point,reach};
}
