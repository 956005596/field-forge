(async()=>{
  'use strict';
  const el=id=>document.getElementById(id);
  const fight=FFDamage.encounter(),{smooth,clamp}=FFDamage;
  const art=el('art'),fx=el('fx'),ctx=fx.getContext('2d'),steps=[...el('steps').children];
  const main=document.querySelector('main');
  const phases=[...(boss?.phases??['鳞甲完整','鳞甲开裂','翼膜撕裂']),'濒死狂暴','灰烬溶解','猎魂完成'];
  const moves=['待机','蓄力','出手','命中','收势'];
  const battleSteps=[...(boss?.jumps??['满血','破甲','断翼']),'狂暴','溶解'];
  let clean=!!boss&&location.hash!=='#battle';
  const tint=boss?.tint.slice(1).match(/../g).map(v=>parseInt(v,16)/255);
  if(boss){
    main.classList.add('collection');
    main.style.setProperty('--tone',boss.hue+'deg');
    for(const key of ['base','sky','mist'])main.style.setProperty('--'+key,boss[key]);
    document.title=boss.name+' · 猎魂图鉴';
    el('notice').textContent='正在唤醒'+boss.name+'…';
    el('name').textContent=boss.name;
    el('move').textContent=boss.move;
    art.setAttribute('aria-label',boss.name);
    el('meter').setAttribute('aria-label',boss.name+'生命');
    for(const id of ['back','next','switch'])el(id).hidden=false;
  }
  const light=FFDaylight.sample((boss?.light??17.1)*60);
  const material=FFDaylight.renderer(art,true,FFDamage.material);
  const image=async url=>{const img=new Image();img.src=url;await img.decode();return img};
  const W=art.width,H=art.height;
  const mask=document.createElement('canvas');
  mask.width=W;mask.height=H;
  const buffer=mask.getContext('2d',{willReadFrequently:true});
  function read(img){
    buffer.clearRect(0,0,W,H);buffer.drawImage(img,0,0);
    return buffer.getImageData(0,0,W,H).data;
  }
  function poseAt(time){
    const elapsed=Math.min(time,fight.duration);
    const part=elapsed%3;
    const clip=part<2?poses.idle:poses.attack;
    const frame=Math.floor((part<2?part:part-2)*clip.fps+1e-6);
    return clip.poses.findLast(p=>p.index<=frame);
  }
  function random(n){
    let v=Math.imul(n^0x145fa,0x45d9f3b);
    v=Math.imul(v^(v>>>16),0x45d9f3b);
    return ((v^(v>>>16))>>>0)/4294967296;
  }
  // Select opaque points on the head, chest and haunch. Never target empty wing gaps.
  function anchors(p){
    const rgba=read(p.color),{head:[x,y],paw:[px,py],wrist,chest,hip}=p.sockets;
    const [cx,cy]=chest??[(x+px)/2,(y+py)/2-34];
    const [hx,hy]=hip??[cx+69,cy-25];
    const points=wrist?
      [[x+11,y+9],[.6*x+.4*wrist[0],y+25],[px+15,py-66],[wrist[0]-16,202],[wrist[0]+36,215],
       [x+36,y-16],[x*.45+px*.55,y*.7+py*.3]]:
      [[x,y],[(x+cx)/2,(y+cy)/2],[cx,cy],[hx,hy],[cx-45,cy+17],[cx+45,cy-8],[(px+cx)/2,(py+cy)/2]];
    return points.map(([a,b])=>{
      for(let j=0;j<80;j++){
        const dx=Math.round(a+Math.cos(j*2.4)*j*.8),dy=Math.round(b+Math.sin(j*2.4)*j*.8);
        if(dx<8||dy<8||dx>=W-8||dy>=H-8)continue;
        if([0,7,-7,7*W,-7*W].every(k=>rgba[4*(dy*W+dx+k)+3]>245))return [dx,dy];
      }
      return [x,y];
    });
  }
  for(const clip of Object.values(poses)){
    await Promise.all(clip.poses.map(async p=>{
      [p.color,p.surface,p.wear]=await Promise.all([p.color,p.surface,p.wear].map(image));
      if([p.color,p.surface,p.wear].some(img=>img.width!==W||img.height!==H))throw Error('图集尺寸有误');
      p.anchors=anchors(p);
    }));
  }
  const finalPose=poseAt(fight.duration);
  const data=read(finalPose.wear);
  // The material boundary and the release time of each fragment share the
  // exact blue channel, including WebP quantization. Rewinding is deterministic.
  const debris=[];
  for(let i=1;i<7000&&debris.length<530;i++){
    const x=Math.floor(random(i*8)*W),y=Math.floor(random(i*8+1)*H),j=(y*W+x)*4;
    if(data[j+3]<244||data[j+1]/255>.84)continue;
    const born=(data[j+2]/255+.09)/1.26*fight.burn;
    const lift=random(i*8+2),angle=random(i*8+3)*6.2832;
    debris.push({x,y,born,angle,life:.52+.87*lift,vx:(x-238)*.24+56*Math.cos(angle),
      vy:-38-110*lift,scale:1.1+random(i*8+4)**3*5,spin:random(i*8+5)*10-5});
  }
  const zone=i=>(i*3+Math.floor(i/5))%7;
  function target(p,e){return p.anchors[zone(e.id)]}
  function contact(p,e){
    if(!e||e.dt>.19)return [0,0,0];
    const [x,y]=target(p,e);
    return [x/W,y/H,(1-smooth(0,.19,e.dt))*(e.crit?1.18:.88)];
  }
  function flare(x,y,r,color,power){
    const grad=ctx.createRadialGradient(x,y,0,x,y,r);
    grad.addColorStop(0,color);grad.addColorStop(1,'transparent');
    ctx.globalAlpha=clamp(power);ctx.fillStyle=grad;
    ctx.fillRect(x-r,y-r,2*r,2*r);
  }
  function cut(e,pose){
    const u=e.dt/.195;
    if(u>=1)return;
    const [x,y]=target(pose,e);
    const gold=e.crit,tint=gold?'#ff8c36':'#6deaff';
    const reach=(gold?113:67)*(.8+random(e.id)*.46);
    const fade=1-smooth(.13,1,u);
    ctx.save();
    ctx.translate(x,y);
    ctx.rotate((e.id%2?-.72:.85)+(random(e.id*51)-.5)*.73);
    ctx.globalCompositeOperation='lighter';
    flare(0,0,gold?42:24,tint,.56*fade);
    const a=-reach*(.77-u*.96),b=reach*(.32+u*.88);
    const rim=ctx.createLinearGradient(a,0,b,0);
    rim.addColorStop(0,'transparent');rim.addColorStop(.35,tint);rim.addColorStop(.76,'#fff9d8');rim.addColorStop(1,'transparent');
    for(const thick of [1,.25]){
      const w=(gold?10:5)*thick*fade;
      ctx.globalAlpha=fade*(thick===1?.53:1);ctx.fillStyle=thick===1?rim:'#fffdf4';
      ctx.beginPath();ctx.moveTo(a,8);ctx.quadraticCurveTo((a+b)*.5,-w-8,b,4);
      ctx.quadraticCurveTo((a+b)*.5,w-8,a,8);ctx.fill();
    }
    ctx.rotate(1.57);
    ctx.fillStyle=gold?'#fff3a5':'#d0faff';ctx.globalAlpha=fade;
    const length=(gold?27:14)*fade;
    ctx.beginPath();ctx.moveTo(-length,0);ctx.lineTo(0,-1.75);ctx.lineTo(length,0);ctx.lineTo(0,1.75);ctx.fill();
    ctx.restore();
  }
  function sparks(e){
    if(e.dt>.42)return;
    const [x,y]=target(poseAt(e.at),e),u=e.dt/.42;
    ctx.save();ctx.globalCompositeOperation='lighter';ctx.lineCap='round';
    for(let j=0;j<(e.crit?12:5);j++){
      const seed=e.id*739+j,r=random(seed)*Math.PI*2;
      const speed=(.4+random(seed+30))*(e.crit?98:58);
      const a=speed*Math.cos(r),b=speed*Math.sin(r)-20;
      ctx.strokeStyle=e.crit?'#ffb655':(j%2?'#a6e5ff':'#fff1ad');
      ctx.lineWidth=j===0?2:1;ctx.globalAlpha=(1-u)**1.4;
      ctx.beginPath();ctx.moveTo(x+a*u,y+b*u+43*u*u);
      ctx.lineTo(x+a*(u+.096),y+b*(u+.096)+43*u*u);ctx.stroke();
    }
    ctx.restore();
  }
  function chips(e,loss){
    if(!e.crit||loss<.35)return;
    const [x,y]=target(poseAt(e.at),e),t=e.dt;
    for(let j=0;j<5;j++){
      const id=e.id*113+j;
      const size=(2+random(id)*5)*(1-smooth(.26,.7,t));
      const a=random(id+8)*2.9+.12;
      ctx.save();
      ctx.translate(x+Math.cos(a)*t*230,y-Math.sin(a)*t*183+440*t*t);
      ctx.rotate(t*random(id+32)*18);
      ctx.globalAlpha=1-smooth(.35,.64,t);
      ctx.fillStyle='#442239';ctx.strokeStyle=boss?.accent??'#ffaf54';ctx.lineWidth=1.1;
      ctx.beginPath();ctx.moveTo(-size,-size*.7);ctx.lineTo(size*.55,-size);
      ctx.lineTo(size,size*.42);ctx.lineTo(-size*.4,size*.8);ctx.closePath();
      ctx.fill();ctx.stroke();ctx.restore();
    }
  }
  function number(e){
    if(!e.label||e.dt>.57)return;
    const t=e.dt/.57,lane=(e.id/2)%3;
    const x=[111,233,365][lane]+(random(e.id*98)-.5)*18;
    const y=69-75*t+(lane===1?-14:1);
    ctx.save();ctx.translate(x,y);ctx.rotate(-.06);
    const scale=.88+.23*(1-smooth(.02,.27,t));
    ctx.scale(scale,scale);ctx.globalAlpha=1-smooth(.49,1,t);
    ctx.font='italic 800 '+(e.crit?28:21)+'px Georgia,serif';
    ctx.textAlign='center';ctx.fillStyle=e.crit?'#ffe296':'#e6faff';
    ctx.lineJoin='round';ctx.lineWidth=4;ctx.strokeStyle='#381727';
    const digit=e.label.toLocaleString('en-US');
    ctx.strokeText(digit,0,0);ctx.fillText(digit,0,0);
    ctx.restore();
  }
  function breakup(t){
    ctx.save();
    for(const d of debris){
      const a=t-d.born;
      if(a<0||a>d.life)continue;
      const u=a/d.life;
      const x=d.x+a*d.vx+18*u*u,y=d.y+d.vy*a+33*a*a;
      const r=d.scale*(1-u);
      ctx.globalCompositeOperation='lighter';
      if(d.scale>3)flare(x,y,r*4,boss?.tint??'#ff6621',.48*(1-u));
      ctx.save();ctx.translate(x,y);ctx.rotate(d.angle+a*d.spin);
      ctx.globalAlpha=smooth(0,.045,a)*(1-smooth(.47,1,u));
      if(d.scale>4&&u>.2){
        ctx.globalCompositeOperation='source-over';ctx.fillStyle='#581c2d';
        ctx.strokeStyle=boss?.accent??'#ff9843';ctx.lineWidth=.9;
      }else ctx.fillStyle=u<.36?(boss?.accent??'#fff183'):(boss?.tint??'#ff7928');
      ctx.beginPath();ctx.moveTo(-r*.4,-r);ctx.lineTo(r*.65,-.34*r);ctx.lineTo(.16*r,r*1.35);ctx.lineTo(-.67*r,r*.14);ctx.closePath();
      ctx.fill();if(d.scale>4&&u>.2)ctx.stroke();ctx.restore();
    }
    ctx.restore();
  }
  // In the bestiary, pause after the blink (idle frame 26) to show the eyes.
  const battleTimes=[0,fight.lead+4.65,fight.lead+(boss?7.55:7.35),fight.lead+9.52,fight.death+1.28];
  const motionTimes=[0,2+8/24,2+10/24,2.5,2+17/24];
  let duration,checkpoints;
  function draw(time){
    const state=fight.sample(clean?0:time),{stage,hp,max,count,events,loss,dissolve,age}=state;
    const p=poseAt(clean?time:state.combat);
    state.tint=tint;
    state.a=contact(p,events[0]);state.b=contact(p,events[1]);state.wear=p.wear;
    material.draw({img:p.color,row:0},{img:p.surface,row:0},0,light,state);
    el('shadow').style.opacity=1-smooth(.02,.78,dissolve);
    ctx.resetTransform();ctx.clearRect(0,0,fx.width,fx.height);
    ctx.setTransform(1.5,0,0,1.5,72,172.8);
    for(const e of events){cut(e,p);sparks(e);chips(e,loss)}
    if(time>=fight.death)breakup(time-fight.death);
    for(const e of events)number(e);
    const percent=Math.ceil(100*hp/max);
    el('hits').textContent=count.toLocaleString('en-US');
    el('percent').textContent=percent+'%';
    el('meter').setAttribute('aria-valuenow',percent);
    el('life').style.transform='scaleX('+hp/max+')';
    const phase=clean?motionTimes.findLastIndex(t=>t<=time+.00001):stage;
    el('phase').textContent=(clean?moves:phases)[phase];
    el('rate').textContent=hp===0?'战斗结束':(age<0?'蓄势中':fight.rate+' 次 / 秒');
    const cursor=time/duration*100+'%';
    el('rail').style.setProperty('--p',cursor);el('timeline').value=time;
    el('timeline').setAttribute('aria-valuetext',el('phase').textContent+(clean?'':' '+percent+'%'));
    steps.forEach((b,i)=>b.setAttribute('aria-pressed',i===Math.min(phase,4)));
  }
  let position=0,playing=true,previous=0,request;
  function tick(now){
    if(previous)position=(position+Math.min(.2,(now-previous)*.001)*Number(el('speed').value))%duration;
    previous=now;draw(position);request=requestAnimationFrame(tick);
  }
  function play(active){
    cancelAnimationFrame(request);playing=active;previous=0;
    el('play').setAttribute('aria-label',playing?'暂停':'播放');
    el('go').toggleAttribute('hidden',playing);el('pause').toggleAttribute('hidden',!playing);
    if(active)request=requestAnimationFrame(tick);
  }
  function seek(time){play(false);position=time;draw(position)}
  el('timeline').oninput=e=>seek(e.target.valueAsNumber);
  el('play').onclick=()=>play(!playing);
  el('again').onclick=()=>{seek(0);play(true)};
  function configure(){
    duration=clean?3:fight.end;
    checkpoints=clean?motionTimes:battleTimes;
    main.classList.toggle('clean',clean);
    el('combo').hidden=el('rate').hidden=clean;
    el('move').hidden=!clean;
    el('kind').textContent=clean?boss.family:(material.full?'高频演练':'简化光照');
    el('switch').textContent=clean?'千连击演练 ›':'‹ 只看招式';
    if(boss)el('next').href=boss.next+'.html'+(clean?'':'#battle');
    el('timeline').max=duration;
    el('timeline').setAttribute('aria-label',clean?'动作进度':'战斗进度');
    el('steps').setAttribute('aria-label',clean?'跳转到动作阶段':'跳转到战斗阶段');
    el('rail').replaceChildren();
    steps.forEach((b,i)=>{
      b.textContent=(clean?moves:battleSteps)[i];
      b.onclick=()=>seek(checkpoints[i]);
      const mark=document.createElement('i');
      mark.style.left=checkpoints[i]/duration*100+'%';el('rail').appendChild(mark);
    });
  }
  el('switch').onclick=()=>{clean=!clean;configure();seek(0);play(true)};
  configure();
  art.addEventListener('relight',()=>draw(position));
  document.addEventListener('visibilitychange',()=>{previous=0});
  draw(0);el('notice').hidden=true;play(true);
})().catch(e=>{document.getElementById('notice').textContent='预览加载失败 · '+e.message;console.error(e)});
