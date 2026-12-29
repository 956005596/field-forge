// Analytic damage timeline and optional material pass for FFDaylight.
// Sampling by elapsed simulation time makes hit counts independent of render FPS.
(function(root){
  'use strict';
  const clamp=x=>Math.max(0,Math.min(1,x));
  const smooth=(a,b,x)=>{const u=clamp((x-a)/(b-a));return u*u*(3-2*u)};
  function encounter({rate=100,hits=1000,base=10000,period=100,bonus=100000,lead=.8,burn=2.5,hold=1.4}={}){
    if(![rate,hits,base,period].every(n=>Number.isSafeInteger(n)&&n>0)||
       ![bonus,lead,hold].every(n=>Number.isFinite(n)&&n>=0)||!Number.isFinite(burn)||burn<=0)
      throw Error('Invalid encounter timing');
    // Vary damage within each critical window. The periodic term sums to
    // zero over a full window, so direct seeks and incremental playback agree.
    const total=n=>n*base+Math.floor(n/period)*bonus+
      Math.round(base*period*.022*Math.sin(2*Math.PI*(n%period)/period));
    const group=Math.max(1,Math.round(rate/10));
    const max=total(hits),duration=hits/rate,death=lead+duration,end=death+burn+hold;
    function sample(seconds){
      const time=Math.min(end,Math.max(0,seconds));
      const age=time-lead;
      const count=time>=death?hits:Math.max(0,Math.floor(age*rate+1e-7));
      const hp=max-total(count),loss=1-hp/max;
      const dissolve=clamp((time-death)/burn);
      const stage=hp===0?(dissolve>=1?5:4):loss>=.85?3:loss>=.6?2:loss>=.3?1:0;
      // Display one event per batch. A single floating value covers two batches.
      const shown=Math.floor(count/group)+(count===hits&&hits%group!==0?1:0);
      const events=[];
      for(let i=shown;i>0&&events.length<7;--i){
        const n=Math.min(hits,i*group),dt=age-n/rate;
        if(dt>.78)break;
        const start=Math.max(0,(i-1)*group),value=total(n)-total(start);
        const crit=Math.floor(n/period)>Math.floor(start/period);
        const label=(i%2===0||n===hits)?total(n)-total(Math.floor((i-1)/2)*2*group):0;
        events.push({id:i,dt,at:n/rate,crit,value,label});
      }
      return {time,age,count,hp,max,loss,dissolve,stage,events,combat:Math.min(duration,Math.max(0,age))};
    }
    return {sample,end,death,duration,burn,lead,rate,group,hits};
  }
  // Wear map channels: cracks, membrane perforation, burn order in rest space.
  const uniforms=`
    uniform sampler2D wearMap;
    uniform vec4 injury;
    uniform vec3 strikeA,strikeB,fractureTint;
    float contact(vec3 hit){
      vec2 v=(uv-hit.xy)*vec2(1.25,1.);
      return hit.z*max(0.,1.-dot(v,v)*56.);
    }`;
  const shade=`
    vec3 field=texture2D(wearMap,uv).rgb;
    float loss=injury.x, dead=injury.y, rage=injury.z;
    float intensity=contact(strikeA)+contact(strikeB);
    float broken=smoothstep(.26,.42,loss);
    float cut=smoothstep(.38,.99,loss);
    float heat=smoothstep(.66-.23*cut,.96-.21*cut,field.r)*broken*(1.-glow);
    float charred=smoothstep(.38-.18*cut,.79-.2*cut,field.r)*broken*(1.-glow);
    float tear=field.g+smoothstep(.46,.98,loss)*.235;
    float hole=smoothstep(1.055,1.105,tear);
    float trim=smoothstep(1.012,1.07,tear)*(1.-hole);
    float pulse=.95+.05*sin(injury.w*10.);
    bool themed=dot(fractureTint,fractureTint)>0.;
    vec3 hot=themed?fractureTint:vec3(1.,.12,.009);
    vec3 lava=mix(hot,themed?mix(hot,vec3(1.),.45):vec3(1.,.63,.12),heat);
    result*=1.-.7*charred-.1*cut;
    result+=(themed?hot*.52:vec3(.52,.06,.009))*charred*cut;
    result=mix(result,lava*1.16,heat*.88);
    result+=(themed?hot:vec3(1.,.34,.038))*trim;
    result+=rage*pulse*(themed?hot*.46:vec3(.46,.066,.01))*(.16+glow+.45*heat+.57*edge);
    result+=vec3(.43,.57,.76)*intensity*intensity;
    paint.a*=1.-hole;
    if(dead>0.){
      float sweep=dead*1.26-.09;
      float dist=field.b-sweep;
      float front=1.-smoothstep(.015,.108,dist);
      float halo=1.-smoothstep(.04,.22,dist);
      float alive=smoothstep(-.013,.02,dist);
      result=mix(result*.65,themed?hot:vec3(.91,.15,.012),halo*.89);
      result+=(themed?mix(hot,vec3(1.),.36):vec3(.91,.76,.18))*front;
      result+=(themed?vec3(.7):vec3(.12,.38,.83))*front*front*front;
      paint.a*=alive;
    }`;
  function link(gl,program,unit){
    const uniform=n=>gl.getUniformLocation(program,n);
    const injury=uniform('injury'),a=uniform('strikeA'),b=uniform('strikeB');
    const tint=uniform('fractureTint'),defaultTint=[0,0,0];
    gl.uniform1i(uniform('wearMap'),unit);
    gl.activeTexture(gl.TEXTURE0+unit);
    gl.bindTexture(gl.TEXTURE_2D,gl.createTexture());
    for(const k of [gl.TEXTURE_WRAP_S,gl.TEXTURE_WRAP_T])gl.texParameteri(gl.TEXTURE_2D,k,gl.CLAMP_TO_EDGE);
    for(const k of [gl.TEXTURE_MAG_FILTER,gl.TEXTURE_MIN_FILTER])gl.texParameteri(gl.TEXTURE_2D,k,gl.LINEAR);
    let image;
    return state=>{
      if(image!==state.wear){
        gl.activeTexture(gl.TEXTURE0+unit);
        gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,state.wear);
        image=state.wear;
      }
      gl.uniform4f(injury,state.loss,state.dissolve,smooth(.82,.92,state.loss),state.time);
      gl.uniform3fv(tint,state.tint??defaultTint);
      gl.uniform3fv(a,state.a);gl.uniform3fv(b,state.b);
    };
  }
  // Offline embedded data URLs also permit a reduced Canvas2D material pass.
  function fallback(canvas){
    const ctx=canvas.getContext('2d',{willReadFrequently:true}),w=canvas.width,h=canvas.height;
    const frame=ctx.createImageData(w,h);
    let src,tex,wear;
    return {full:false,draw(color,map,col,light,s){
      const read=img=>{
        ctx.clearRect(0,0,w,h);ctx.drawImage(img,0,0,w,h);
        return ctx.getImageData(0,0,w,h).data;
      };
      if(src!==color.img){src=color.img;tex=read(src);wear=read(s.wear)}
      const pixels=frame.data,cut=smooth(.38,.99,s.loss),opened=smooth(.46,.98,s.loss);
      const broken=smooth(.26,.42,s.loss);
      for(let i=0;i<tex.length;i+=4){
        if(!tex[i+3]){pixels[i+3]=0;continue}
        const tear=wear[i+1]/255+.235*opened;
        const crack=smooth(.66-.23*cut,.96-.21*cut,wear[i]/255)*broken;
        const dist=wear[i+2]/255-(s.dissolve*1.26-.09);
        const front=s.dissolve>0?1-smooth(.015,.13,dist):0;
        const x=(i/4%w)/w,y=Math.floor(i/4/w)/h;
        const flash=hit=>hit[2]*clamp(1-56*((x-hit[0])**2*1.5625+(y-hit[1])**2));
        const bright=(flash(s.a)+flash(s.b))*130;
        if(s.tint){
          for(let c=0;c<3;c++)pixels[i+c]=tex[i+c]+s.tint[c]*(crack*232+front*198)+front*57+bright;
        }else{
          pixels[i]=tex[i]+crack*245+front*255+bright;
          pixels[i+1]=tex[i+1]+crack*92+front*175+bright;
          pixels[i+2]=tex[i+2]+front*50+bright;
        }
        pixels[i+3]=tex[i+3]*(1-smooth(1.055,1.105,tear))*smooth(-.013,.02,dist);
      }
      ctx.putImageData(frame,0,0);
    }};
  }
  const api={encounter,smooth,clamp,material:{uniforms,shade,link,fallback}};
  if(typeof module==='object')module.exports=api;
  else root.FFDamage=api;
})(globalThis);
