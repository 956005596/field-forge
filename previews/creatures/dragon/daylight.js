// Field Forge creature lighting. Wall time drives an art-directed 24-hour cycle.
// Directions use image coordinates, just like FF's normal_xy_finish_v1 atlas.
(function(root){
  'use strict';
  const palettes={
    // zenith, sky, haze, ridge, rock, ground, sunlight, ambient
    midnight:'070c24 152553 708cba 283965 171936 383658 a5daff 8ca6e2',
    before:'11122d 503f79 d18e97 4c416e 32254b 563b55 b2baff ac9ed7',
    dawn:'422a56 c56c76 ffdc9e ac6879 663c57 b06754 ffb873 eebec9',
    morning:'1f466c 83b5cb ffe3bb 658ca5 354f6c a4897b ffe0a6 e0eeff',
    noon:'123765 4896d1 ddf6fc 6c9bc2 324d73 718c9d fff6df dfefff',
    afternoon:'37457b 9589ad ffd79b 9a7791 56375c b06952 ffc882 edcfda',
    sunset:'2a132a 9a3d47 ffa55c 973e4c 4c1d39 aa5241 ff893e f5acc0',
    dusk:'190e35 5b376d e07b81 59395a 2a1c44 5c314b ff9675 af98dc',
    night:'080d24 202855 7481b4 373668 221c40 3b3254 a8d5ff 9a9ddd'
  };
  const stops=[[0,'midnight'],[4,'midnight'],[5.4,'before'],[6.4,'dawn'],[8.5,'morning'],
    [12,'noon'],[14,'noon'],[16.5,'afternoon'],[17.85,'sunset'],[18.9,'dusk'],[20,'night'],[24,'midnight']];
  const rgb=hex=>[0,2,4].map(i=>parseInt(hex.slice(i,i+2),16)/255);
  const css=v=>'rgb('+v.map(x=>Math.round(x*255)).join(',')+')';
  const mix=(a,b,t)=>a.map((x,i)=>x+(b[i]-x)*t);
  const clamp=x=>Math.max(0,Math.min(x,1));
  const smooth=t=>t*t*(3-2*t);
  const colors=Object.fromEntries(Object.entries(palettes).map(([k,v])=>[k,v.split(' ').map(rgb)]));
  const arc=h=>{
    const a=(h-6)*Math.PI/12;
    return {x:-Math.cos(a),height:Math.sin(a),visibility:smooth(clamp((Math.sin(a)+.14)*4))};
  };
  function sample(minutes){
    const hour=((minutes%1440+1440)%1440)/60;
    const i=stops.findIndex(([h])=>h>hour);
    const [a,from]=stops[i-1],[b,to]=stops[i];
    const k=smooth((hour-a)/(b-a));
    const [top,sky,haze,ridge,rock,ground,key,ambient]=colors[from].map((v,n)=>mix(v,colors[to][n],k));
    const sun=arc(hour),moon=arc(hour+12);
    // Short twilight hand-off so that direction stays continuous at the horizon.
    const day=smooth(clamp((sun.height+.24)/.29));
    const x=sun.x*day+moon.x*(1-day);
    const h=Math.abs(sun.height);
    return {hour,sun,moon,day,x,h,top,sky,haze,ridge,rock,ground,key,ambient,
      direction:[x,-(.28+.8*h),.42+.23*h]};
  }
  function localMinutes(time=new Date()){
    return time.getHours()*60+time.getMinutes()+time.getSeconds()/60;
  }

  const vertex=`
    attribute vec2 pos;
    varying vec2 uv;
    void main(){
      uv=vec2(pos.x,-pos.y)*0.5+0.5;
      gl_Position=vec4(pos,0.,1.);
    }`;
  const fragment=effect=>`
    precision highp float;
    varying vec2 uv;
    uniform sampler2D base, surface;
    uniform vec4 tile, normalTile;
    uniform vec2 px;
    uniform vec3 lightDir, keyColor, ambientColor;
    uniform float day;
    ${effect?.uniforms??""}
    void main(){
      vec2 st=tile.xy+tile.zw*uv;
      vec4 paint=texture2D(base,st);
      vec3 map=texture2D(surface,normalTile.xy+normalTile.zw*uv).rgb;
      vec3 l=normalize(lightDir);
      vec2 dl=normalize(l.xy)*px;
      // Width in texels stays constant when the preview is scaled.
      float nearEdge=texture2D(base,st+dl*1.7).a;
      float farEdge=texture2D(base,st+dl*6.).a;
      float edge=1.-.64*nearEdge-.36*farEdge;
      vec2 q=clamp((map.rg*255.-128.)/127.,-.96,.96);
      vec3 n=normalize(vec3(q,sqrt(max(.03,1.-dot(q,q)))));
      float web=1.-smoothstep(.105,.31,map.b);
      float metal=smoothstep(.455,.62,map.b);
      float glow=smoothstep(.71,.89,map.b);
      float exposure=clamp(.47+dot(uv-vec2(.5,.49),l.xy)*1.34,.03,1.);
      float ndl=max(dot(n,l),0.);
      float spec=pow(max(dot(n,normalize(l+vec3(0.,0.,1.))),0.),mix(14.,34.,metal));
      float steep=pow(1.-n.z,2.);
      vec3 baseColor=paint.rgb;
      vec3 ambient=ambientColor*mix(.85,.73,day);
      vec3 direct=keyColor*(.24+.65*exposure)*(.37+.60*day);
      vec3 result=baseColor*(ambient+direct*(.33+1.08*ndl));
      result+=vec3(.026,.043,.084)*(1.-day)*(.58+ndl);
      result+=direct*spec*(.09+.32*metal);
      result+=keyColor*(.31*steep*ndl+edge*(.24+.53*exposure));
      // Light through thin wing skin and self-illuminated eyes/ember seams.
      result+=web*baseColor*keyColor*(.20+.26*day)*(.32+exposure);
      result=mix(result,max(result,baseColor*vec3(1.45,1.24,1.1)),glow);
      ${effect?.shade??""}
      gl_FragColor=vec4(min(result,vec3(1.)),paint.a);
    }`;

  // One texture per pass. Replace only when crossing a packed page boundary.
  function renderer(canvas,embedded=false,effect=null){
    const gl=(embedded||location.protocol!=='file:')&&canvas.getContext('webgl',{
      antialias:false,depth:false,stencil:false,premultipliedAlpha:false
    });
    if(!gl)return effect?effect.fallback(canvas):flatRenderer(canvas);
    let program,samplers,uniforms,pass;
    function init(){
      program=gl.createProgram();
      for(const [type,src] of [[gl.VERTEX_SHADER,vertex],[gl.FRAGMENT_SHADER,fragment(effect)]]){
        const shader=gl.createShader(type);
        gl.shaderSource(shader,src);gl.compileShader(shader);
        if(!gl.getShaderParameter(shader,gl.COMPILE_STATUS))throw Error(gl.getShaderInfoLog(shader));
        gl.attachShader(program,shader);gl.deleteShader(shader);
      }
      gl.linkProgram(program);
      if(!gl.getProgramParameter(program,gl.LINK_STATUS))throw Error(gl.getProgramInfoLog(program));
      gl.useProgram(program);
      const loc=gl.getAttribLocation(program,'pos');
      gl.bindBuffer(gl.ARRAY_BUFFER,gl.createBuffer());
      gl.bufferData(gl.ARRAY_BUFFER,new Float32Array([-1,-1,3,-1,-1,3]),gl.STATIC_DRAW);
      gl.enableVertexAttribArray(loc);
      gl.vertexAttribPointer(loc,2,gl.FLOAT,false,0,0);
      uniforms=Object.fromEntries(['tile','normalTile','px','lightDir','keyColor','ambientColor','day']
        .map(k=>[k,gl.getUniformLocation(program,k)]));
      pass=effect?.link(gl,program,2);
      samplers=['base','surface'].map((key,i)=>{
        gl.uniform1i(gl.getUniformLocation(program,key),i);
        gl.activeTexture(gl.TEXTURE0+i);
        gl.bindTexture(gl.TEXTURE_2D,gl.createTexture());
        for(const axis of [gl.TEXTURE_WRAP_S,gl.TEXTURE_WRAP_T])
          gl.texParameteri(gl.TEXTURE_2D,axis,gl.CLAMP_TO_EDGE);
        for(const mode of [gl.TEXTURE_MAG_FILTER,gl.TEXTURE_MIN_FILTER])
          gl.texParameteri(gl.TEXTURE_2D,mode,gl.LINEAR);
        return null;
      });
    }
    init();
    canvas.addEventListener('webglcontextlost',event=>event.preventDefault());
    canvas.addEventListener('webglcontextrestored',()=>{init();canvas.dispatchEvent(new Event('relight'))});
    function bind(unit,record,col,uniform){
      const {img,row}=record;
      if(samplers[unit]!==img){
        gl.activeTexture(gl.TEXTURE0+unit);
        gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,img);
        samplers[unit]=img;
      }
      const sx=canvas.width/img.naturalWidth,sy=canvas.height/img.naturalHeight;
      gl.uniform4f(uniform,col*sx,row*sy,sx,sy);
    }
    return {full:true,draw(color,map,col,s,state){
      if(gl.isContextLost())return;
      gl.viewport(0,0,canvas.width,canvas.height);
      bind(0,color,col,uniforms.tile);bind(1,map,col,uniforms.normalTile);
      gl.uniform2f(uniforms.px,1/color.img.naturalWidth,1/color.img.naturalHeight);
      gl.uniform3fv(uniforms.lightDir,s.direction);
      gl.uniform3fv(uniforms.keyColor,s.key);gl.uniform3fv(uniforms.ambientColor,s.ambient);
      gl.uniform1f(uniforms.day,s.day);
      if(pass)pass(state);
      gl.drawArrays(gl.TRIANGLES,0,3);
    }};
  }
  // File URLs cannot upload local images to WebGL in many browsers.
  function flatRenderer(canvas){
    const ctx=canvas.getContext('2d');
    return {full:false,draw({img,row},map,col,s){
      const {width:w,height:h}=canvas;
      ctx.clearRect(0,0,w,h);
      ctx.drawImage(img,col*w,row*h,w,h,0,0,w,h);
      ctx.globalCompositeOperation='source-atop';
      const g=ctx.createLinearGradient(w*(.5+.47*s.x),0,w*(.5-.47*s.x),h);
      g.addColorStop(0,'rgba('+s.key.map(k=>Math.round(k*255)).join(',')+',.27)');
      g.addColorStop(.53,'rgba(19,32,86,'+(.26-.22*s.day)+')');
      g.addColorStop(1,'rgba(10,12,44,'+(.54-.28*s.day)+')');
      ctx.fillStyle=g;ctx.fillRect(0,0,w,h);ctx.globalCompositeOperation='source-over';
    }};
  }
  const api={sample,localMinutes,css,mix,renderer};
  if(typeof module==='object')module.exports=api;
  else root.FFDaylight=api;
})(globalThis);
