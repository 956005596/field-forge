// Pose coordinates are in the same 1254-unit design space as the drawing.
const {sin,cos,PI,min,max}=Math;
const clamp=x=>min(1,max(0,x));
export function pose(frame,count){
 const t=2*PI*(frame%count)/count;
 const breath=(1-cos(t))/2;
 const sway=sin(t);
 const handX=9*breath+5*sway,handY=-18*breath+5*sway;
 const turn=.039*breath+.011*sin(t*2);
 const angle=Math.atan2(.595,.804)+turn;
 const grip=[405+handX,684+handY];
 const rotate=(x,y)=>[grip[0]+(x-405)*cos(turn)-(y-684)*sin(turn),
                      grip[1]+(x-405)*sin(turn)+(y-684)*cos(turn)];
 const guard=rotate(471,733);
 const tip=[guard[0]+743*cos(angle),guard[1]+743*sin(angle)];
 const blink=frame===29||frame===30;
 function point(part,x,y){
  if(part==='boots')return [x,y];
  if(part==='grip')return rotate(x,y);
  const weight=clamp((938-y)/420);
  const dx=(9*breath+4*sway)*weight;
  const dy=-(8+10*clamp((518-y)/260))*breath*weight;
  if(part==='scarf'){
   const distance=clamp((485-x)/480);
   const phase=2*t-4.1*distance;
   const flutter=sin(phase)-sin(-4.1*distance);
   const lower=clamp((y-300)/160);
   return [x+dx+distance*(9+7*lower)*breath,
           y+dy+distance*(28*flutter+10*lower*(sin(t+distance)-sin(distance)))];
  }
  if(part==='hair'||part==='face'){
   const tilt=.026*sway-.021*breath;
   const w=part==='hair'?clamp((627-x)/230):0;
   const wind=sin(t*2-w*2.4)-sin(-w*2.4);
   return [x+dx+(239-y)*tilt+w*6*breath,
           y+dy+(x-630)*tilt+w*wind*9];
  }
  if(part==='arms'){
   if(x<550){
    const reach=clamp((y-380)/197);
    return [x+dx+(handX-dx)*reach,y+dy+(handY-dy)*reach];
   }
   const reach=clamp((y-376)/270);
   return [x+dx+reach*(13*sway+9*breath),y+dy-reach*9*breath];
  }
  if(part==='coat'&&x<500&&y>690){
   const w=clamp((500-x)/275)*clamp((y-690)/198);
   return [x+dx+w*12*breath,y+dy+w*22*sin(2*t-1)+w*22*sin(1)];
  }
  if(part==='sash'&&y>583){
   const w=clamp((y-583)/280);
   return [x+dx+w*17*sin(2*t),y+dy-w*10*breath];
  }
  return [x+dx,y+dy];
 }
 return {point,angle,guard,grip,tip,blink};
}
