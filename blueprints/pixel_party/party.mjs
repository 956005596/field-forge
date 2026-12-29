// Pixel coordinates on an 80×72 grid. Each stamp is inked before compositing.
// No mesh, image input, antialiasing, camera or external dependencies.
import {mkdirSync,writeFileSync,readFileSync} from 'node:fs';
import {spawnSync} from 'node:child_process';
import {fileURLToPath} from 'node:url';
const root=fileURLToPath(new URL('../../',import.meta.url));
const out=root+'previews/pixel-party/';
mkdirSync(out,{recursive:true});
const W=80,H=72, foot=[39,66];
const cast=[
 ['snow','霜渡','剑客','51466e 8991ba c9def2 fffff0','731f45 c22b42 f55343 ff9564'],
 ['tide','潮生','司星','232042 373671 5658a0 9293e2','104264 137687 25b7ab 8cf1cf'],
 ['fox','栗火','猎手','682d40 a64633 e27836 ffc669','723533 ba6329 ee9b34 ffdf77'],
 ['onyx','玄峦','铁卫','33223f 613566 98527c df8c99','43224b 762455 b83456 f86260']
];
const palette={k:'171428',d:'28213f',D:'393358',b:'525479',B:'818db1',i:'b9d4e6',I:'f1ffff',
 s:'ad5450',S:'e98e69',f:'ffc392',F:'ffe6b7',w:'fff8ec',g:'8a442c',G:'d98432',y:'ffcc59',Y:'fff7af',
 t:'0b5264',T:'148c94',v:'3cdbbf',V:'bdffe2',l:'634032',L:'a75b34',p:'db688c',P:'ffafaf'};
for(const [n,,,hair,accent] of cast){
 for(const [chars,colors] of [['hHjJ',hair],['aAcC',accent]]){
  [...chars].forEach((c,i)=>palette[n[0]+c]=colors.split(' ')[i]);
 }
}
// Relative, integer-pixel keyframes. Adjacent clips meet on the same pose.
// Blade angles rotate the hilt as well as the cutting edge. Bow aim is rise
// per 24 horizontal pixels. Hammer offsets are relative to the near hand.
const combo=['attack','attack2','attack3'];
const beats=[
 {
  fps:18,impact:4,
  lean:[0,-1,-2,0,4,5,3,1],bob:[0,1,1,0,1,2,2,2],
  reach:[0,-2,-4,1,6,7,4,1],raise:[0,3,6,7,5,3,2,1],
  blade:[19,-15,-68,-41,-5,20,27,24],
  staff:[2,0,-2,1,6,6,4,3],aim:[0,0,1,1,1,1,0,0],draw:[2,6,11,15,0,0,1,2],
  hammer:[[22,3],[20,-6],[15,-14],[18,-10],[23,-2],[22,3],[21,6],[20,7]]
 },
 {
  fps:20,impact:3,
  lean:[1,0,1,4,4,2,0,-1],bob:[2,3,3,0,-1,-1,0,0],
  reach:[1,0,2,7,7,5,3,2],raise:[1,1,2,8,11,10,8,7],
  blade:[24,29,22,-24,-55,-74,-69,-61],
  staff:[3,4,5,5,2,0,-1,-2],aim:[0,4,7,7,6,4,2,0],draw:[2,8,14,0,0,0,1,2],
  hammer:[[20,7],[19,9],[20,7],[22,-8],[15,-17],[10,-20],[11,-19],[12,-18]]
 },
 {
  fps:14,impact:5,
  lean:[-1,-2,-3,-3,0,5,5,0],bob:[0,0,1,2,0,4,3,0],
  reach:[2,0,-2,-3,1,7,6,0],raise:[7,8,9,10,9,4,3,0],
  blade:[-61,-47,-26,-10,-6,0,5,19],
  staff:[-2,-4,-6,-6,1,17,12,2],aim:[0,-1,-2,-2,-2,-2,-1,0],draw:[2,6,11,15,17,0,0,2],
  hammer:[[12,-18],[6,-21],[-2,-22],[-10,-20],[3,-22],[20,10],[21,6],[22,3]]
 }
];
const moves={
 snow:['横斩','反撩','突刺'],tide:['点杖','挑杖','重压'],
 fox:['平射','仰射','三矢齐发'],onyx:['横击','上挑','重砸']
};

// Palette aliases are local to the character, so the same cel can have different dyes.
function sprite(id,action,frame){
 const board=Array.from({length:H},()=>Array(W).fill('.'));
 const stage=combo.indexOf(action),beat=beats[stage];
 const active=!!beat,walk=action==='walk',hit=action==='hit',down=action==='kneel';
 const i=frame;
 const step=walk?[0,3,5,3,0,-3,-5,-3][i]:0;
 const lean=active?beat.lean[i]:hit?[0,-3,-4,-3,-1,0,0,0][i]:0;
 const bounce=walk?[0,-1,0,1,0,-1,0,1][i]:active?beat.bob[i]:down?[0,1,2,4,6,7,8,8][i]:[0,-1,-1,-1,0,0,1,0][i];
 const X=38+lean,Y=bounce, wave=[0,-1,-2,-1,0,1,2,1][active&&i===7?0:i];
 function put(x,y,c){if(x<0||x>=W||y<0||y>=H)throw Error([id,action,i,x,y]);board[y][x]=c}
 function stamp(x,y,art,flip=false){
  const rows=art.trim().split('\n').map(s=>s.trim());
  const width=Math.max(...rows.map(r=>r.length));
  const points=[];
  rows.forEach((row,v)=>[...row].forEach((c,u)=>{
    if(c!=='.') points.push([x+(flip?width-1-u:u),y+v,c]);
  }));
  for(const [u,v] of points){put(u-1,v,'k');put(u+1,v,'k');put(u,v-1,'k');put(u,v+1,'k')}
  for(const p of points) put(...p);
 }
 function line(x,y,x1,y1,c,r=0){
  const n=Math.max(1,Math.abs(x1-x),Math.abs(y1-y));
  for(let q=0;q<=n;q++){
   const u=Math.round(x+(x1-x)*q/n),v=Math.round(y+(y1-y)*q/n);
   for(let a=-r;a<=r;a++)for(let b=-r;b<=r;b++)if(a*a+b*b<=r*r)put(u+a,v+b,c);
  }
 }
 function rod(x,y,x1,y1,c,r){line(x,y,x1,y1,'k',r+1);line(x,y,x1,y1,c,r)}
 const mage=id==='tide',fox=id==='fox',tank=id==='onyx',sword=id==='snow';
 // Flowing tails are separate cels, with the tip two beats behind the collar.
 if(!tank){
  for(let q=0;q<24;q++){
   const x=X-6-q,y=Y+32+Math.round(q*(mage ? .87 : .2)+Math.sin(q*.25+(active&&i===7?0:i)*.79)*2);
   const n=6-Math.floor(q/5);
   line(x,y-1,x,y+n,'k');line(x,y,x,y+n-1,mage?'H':'A');
   put(x,y,mage?'j':'c');if(q===19||q===21)line(x,y,x,y+n-1,'y');
  }
 }
 if(mage)stamp(X-15,Y+20,`
 ...hHHHHHHHHHHH
 ..hHjjjHHHjHjHHh
 ..HHHHHHHhHHHHHh
 .HjjHHHHHhhHHHhh
 .HjHHHHhhhhhHhhh
 .HHHHHhhhhhhhhhh
 HHjHHHhhhhhhhhhhh
 HjjHHHhhhhhhhhhhh
 HHHHHhhhhhhhhhhhh
 HHHHhhhhhhhhhhhhh
 .HHHhhhhhhhhhhhhh
 .HHhhhhhhhhhhhhhh
 HHhhhhhhhhhhhhhhh
 HHhhhhhhhhhhhhhhh
 Hhhhhhhhhhhhhhhhhh
 hhhhhhhhhhhhhhhhhhh
 .hhhhhhhhhhhhhhhhhh
 .hhhhh.hhhhh.hhhhhh
 ..hhh...hhh....hhh
 ..hh....hh......h`);
 if(fox){
  for(let q=0;q<3;q++){
   const x=X-19+2*q,y=Y+19+q*3;
   rod(x,y,X+1,Y+46,'L',0);
   stamp(x-2,y-2,'i.I\nBii\n.Bi\n..B');
  }
  rod(X-15,Y+29,X-6,Y+44,'l',3);
  line(X-17,Y+29,X-12,Y+27,'G',1);
 }
 // Contact feet share the same baseline. Bent knees and lifted heels are keyed separately.
 for(const sign of [1,-1]){
  const lift=walk?Math.max(0,sign*[3,2,0,-2,-3,-2,0,2][i]):0;
  const x=38+sign*((tank?10:mage?4:6)+step+(down?Math.floor(Y/2):0))+(sign===1?Math.max(0,lean):0);
  const y=65-lift;
  rod(X+sign*4,Y+46,x,y-5,sign>0?'d':'D',tank?5:3);
  stamp(x-4,y-9,tank?`
 .BbDDDDbb
 iBbbDDDDD
 .bGGyyGGg
 .DBBBbbD
 .DBBbbDD
 .DbbDDDbb
 .bDDDDbBiib
 bDbBBbbbbbbD
 DDDDDDDDDDDD
 dddddddddddd`:`
 .bbDDDDD
 iBBbbbbD
 .GGyGGg
 .lLLllg
 .DbbDDd
 .DbbDDd
 .DbDDDbb
 .bDDbBBbb
 DDDDDDDDDD
 dddddddddd`);
 }
 if(tank){
  // Layered hip guards with brass rivets.
  for(const dir of [-1,1])stamp(X+(dir<0?-16:5),Y+38,`
 ....BbbDDd
 ...BbbDDddd
 ..BbbDDddda
 .BBBBbbbbbD
 .bDDbDDDDDd
 bbybDDDyDdd
 bbbbbbDDDDD
 DbbDDDDDDdd
 DbbyDDDDydd
 DbbbbbbDDDD
 DDDDDDDDddd
 AyyGGGGGggg
 aaAAAAaaaaa
 .aaa...aa`,dir>0);
 }
 // Rear sleeve and raised hand.
 const thrust=active?beat.reach[i]:0;
 const raised=active?beat.raise[i]:0;
 const press=mage && stage===2 && (i===5 || i===6);
 const reach=mage ? (press ? -9 : Math.round(thrust*.28)) : fox ? Math.round(thrust*.8) : 0;
 const handX=X+(tank?15:mage?18:fox?16:12)+reach;
 const handY=Math.min(4,Y)+(fox?39:42)-(mage||fox?raised:0)+(press?4:0);
 const elbowX=Math.floor((X+7+handX)/2),elbowY=Math.floor((Y+34+handY)/2)+2;
 rod(X+7,Y+34,elbowX,elbowY,mage?'b':'D',4);
 rod(elbowX,elbowY,handX,handY,mage?'B':'D',3);
 line(elbowX,elbowY-2,handX,handY-2,mage?'I':'b');
 if(mage){
  stamp(handX-9,handY-4,`
 ...iIBByG
 ..iIBBBYG
 .iIBBbbYG
 iiBBbbbYG
 iBBBbbbYG
 BBbbbbbYG
 BbbbbbbYG
 BbbbbbbyG
 bbbbbbyG
 bbbbbyG
 bbbyyG
 byyGg
 yGg`);
 }
 stamp(handX-3,handY-3,'..iiBbb\n.iBBbbD\n.ByyGgg\n.DbfSSs\n..SfFSs\n..sfSS\n...ss');
 // Hem, outer coat and lapels.
 stamp(X-11,Y+36,mage?`
 ....TcccccCAAAAAAA
 ...TcccCccAAAAAAAa
 ...TcccCcAAAAAAAaa
 ..TcccCcAAAAAAaAaaa
 ..TccCccAAAAAaaaAAa
 .TccCccAAAAAaaaaAAaa
 .TccCccAAAAaaaaaAAaa
 TccCcAAAAAaaaaaaaAAa
 TccCcAAyyyGaaaaaaAAaa
 TccCccAAygaaaaaaaAAaa
 TcccAcAAgaaaaaaaaAAaa
 TcCcAAAAaaaayyaaaAAAa
 TcccAAaaaaaayGaaAAAaaa
 TccAAAAaaaaaaaaAAAAaaa
 TcAAyyyaaaaaaaAAAyyGaa
 GyGGAAAyyyGGyyyyyGaaaa
 .aAAAaaaaaaaaaaaaaaa
 ..aa...aaaaaaa...aa`:`
 ...bbDDDDDDDDDDDDD
 ..bbDDDDDDDDDDDDdd
 ..bbDDDDDDDDDDDddd
 ..bDDDDDDDDDDDdddd
 .bbDDDbbDDDDDDddddd
 .bDDDDbDDDDDDDddddd
 .bDDDDbDDDdDDDddddd
 bDDDDbbDDDddDDDddddd
 bDDDDbDDDDddDDDddddd
 bDDDDbDDDdddDDDDddddd
 bDDDDbDDDddddDDDddddd
 bDDDDbDDDddddDDDDddddd
 bDDDDbDDdddddDDDbddddd
 bDDDbDDDdd...DDDbddddd
 DDDDbDDdd.....DDbddddd
 GyyGGGgd.......GyyGGgg
 .dddddd.........dddddd`);
 if(mage){
  stamp(X-15,Y+39,`
 .......bbbbbbbbbDDDDDDbb
 .......iiBiBBbBBBBbbbbbB
 ......iiBiIBBBbbbBbbbbbB
 ......iIBiIBBbBBBBbDbbbBB
 .....iIBBiIBBBbBBbbDBbBBB
 .....iIBiiIBBbbBBbbDBbBBBb
 ....iIBBiiBBBbBBbbbDbBBbBB
 ....iIBiiIBBBbBBbbbDDbBbBBb
 ...iIBBiiIBBbBBBbbbDDbBBbBB
 ...iIBiiIBBBbBBBbbDDDbBBBbB
 ..iIBBiiIBBBbBBBbbDDDbBBBbbB
 ..iIBiiIBBBbBBBBbbDDDbBBBbbB
 .iIBBiiIBBBbBBBbbbDDDbBBBbbbB
 .iIBiiIBBBbbBBBbbbDDDbBBBBbbB
 iIBBiiIBBBbBBBBbbDDDDbBBBBbbbB
 iIBiiIBBBbbBBBBbbDDDDbBBBBbbbB
 iiBiiIBBBbbBBBbbbDDDDbBBBBbBBb
 iiiiiIBBbbbBBBbbbDDDDbBBBbByyy
 yyyyiBBBbbBBBBbbbDDDDbByyygggD
 .ggGyyyyyyBBBBbbbbyyyyygggDDD
 ...TTTtttgyyyyyyyGgggttttttt
 .....TvvTTttttttttttTTTTtt
 ......ttTvvTTTTTTTTvvttt`);
 }
 stamp(X-9,Y+30,tank?`
 ...BbBBbDDDDDDbBbB
 .iBBbDbbDDDDbbDBBBb
 iBBbbDDbyyyybDDbbbBD
 iBbbDDDbgYYgbDDDbbbD
 BBbbDDDDbyybDDDDDbDD
 bbbDDDDDDggDDDDDDDDD
 bDDbBBbbDDDDbbBBbDDD
 .DDbbbBBbbbbBBbbbDD
 .dDbbDDbBbbBbDDbDDd
 ..bDDDDDbBBbDDDDDb
 ..DDDDDDDbbbDDDDDD
 ..dDDbbDDDDDDbbDDd
 ..ddDDbbbbbbbbDDdd`:`
 ...iiBBbDDDDDDbb
 ..iiBBbbDDDDDbiib
 .BBibbDDDDDDbiIbD
 .bBBiibDDDDbiIbDD
 .bbBBiibDDbiIbDDD
 .DbbBBiibbiIbDDdd
 .DDbbBBiiIibDDDdd
 .DDbbbBBiibDDDddd
 .DDbbbBiibDDDdddd
 .DbDbbBiibDDDDddd
 .DbDDbiibDDDddddd
 .DDDbiiBDDDdddddd
 ..DDbBBbDDdddddd`);
 stamp(X-9,Y+41,`
 .GGGgggggggggggggG
 LLLLllllllyyyyGllll
 llllgggggyYccYGgggg
 gggggggggGyCCyggggg
 .dddddDDDDGyyGdddd`);
 if(fox){
  stamp(X-10,Y+31,`
 ....vTTTTTttttttT
 ..vTTTTTttttttttTT
 .vTTTTTTttttttttTYy
 vTTTTTTttttttttTYyG
 TTTTTTttttttttTYyGl
 TTTTTttttttttTYyGlt
 TTTTttttttttTYyGltt
 TTTttttttttTYyGlttt
 TTttttttttTYyGltttt
 TttttttttTYyGlttttt
 ttttttttTYyGltttttt`);
  stamp(X-5,Y+42,'..yGGGgg\n.LLLLlllg\n.Lyyyyygg\n.lllYlllg\n.lllllllg\n..gggggg');
 }else if(!tank)stamp(X-4,Y+45,`
 .ccCCccA
 .cccCccA
 .AccccaA
 .AcCccaA
 .AcCCcaA
 .AcCccaA
 .AcYycaA
 .AcygcaA
 .AccccaA
 AAccccaA
 AcyyyGga
 .yGaaag
 ..aa.a`);
 if(mage)stamp(X-10,Y+30,`
 .......iiiIBBbbBi
 ...iiIIIIiBBBBBiIIB
 .iIIIIiiBBBBBBiIIiiB
 IIIiiiBBBBBBBiIIiBBb
 iiiBBbBbBBBiIIIiBBBb
 iBBbBBbBBiIIIiBBbbb
 BBBbbBBiIIIiBBbbbbD
 .BBbBiIIiiBBbbbbDDd
 ..BiIIiiBBBbbbbDDd
 ..iIiiBBBbbbbDDdd
 ..yGGyyyyyyyGGggg`);
 // Broad near sleeve and bracer.
 const draw=active?beat.draw[i]:2;
 const aim=active?beat.aim[i]:0;
 const high=tank && active && beat.hammer[i][1]<=-14;
 const liftBack=high ? Math.max(0,-beat.hammer[i][1]-13) : 0;
 const gripX=fox&&active?handX-4-draw:X-10+Math.round(step*.6)+(mage?0:thrust)-Math.round(liftBack*.55);
 const gripY=fox&&active?handY+Math.round(aim*(7+draw)/24):Y+44-(sword?Math.min(5,raised):raised)-Math.round(liftBack*.55);
 rod(X-8,Y+33,gripX,gripY,'b',4);
 stamp(X-(tank?20:15),Y+30,tank?`
 .....iiIiiBBb
 ...iIiiBBbbDDbb
 ..iIiiBBbbbDDDDb
 .iIiiBBbbbDDDDDDb
 iIiiBBbbbDDDDDDDb
 iBBbbDDbyyybDDDDb
 BBbbDDbgyYygbDDDb
 BbbDDDDbgygbDDDDb
 bbbDDDDDgggDDDDDb
 yyyGggDDDDDDDggGG
 .ggGyyyyyyyyyyGg
 ..dDggggggggggd`:`
 ...ccCccA
 ..cCCccAAA
 .cCCccAAAAa
 cCCccAAAAAa
 cCccAAAaaAa
 ccAAaaayyGa
 cAaaayyGgga
 AayyGggaaa
 yyGgggaaa
 .gaaaaaa`);
 stamp(gripX-5,gripY-6,`
 ..iBBbDD
 .iBBbbDDd
 iBbbDDDdd
 bbyyyyyGg
 .yGGgggDD
 .bBbbDDdd
 ..bBbbDDd
 ..DDbDDdd`);
 stamp(X-10,Y+27,`
 ...ccCCcccccAAAA
 .ccCCcccccccAAAAAa
 cCCccccAAAAAAaaaaaa
 ccAAAccccccAAAAaaaa
 .AAaaAAAAccccccccAAa
 ..aaAAAAAAAccccAAAa
 ....aaAAaaaaaAAAaa
 .......aaaaaaa`);
 const hx=X+2,hy=Y+10+(down?Math.floor(Y/3):0);
 if(sword){
  stamp(hx-17,hy-4,`
 .....jjJJJJjj
 ...jjJJjjjjjjJj
 ..jJJjjjjHHHjjjH
 .jJjjjHHHHHHHjjHH
 .jjjHHhh..hHHHHH
 jjjHHh.....accA
 jjHHh......ayyG
 jHHH.......aAAa
 jHHh
 HHh
 Hh`);
 }
 // Face cel. The eye whites, iris, catchlight and lash are independent pixels.
 stamp(hx-10,hy+3,`
 .....hhhhhhhhhh
 ...hhHHHHHHHHhhhh
 ..hHHHHHHHHHHHHhhh
 .hHHHHHHHHHHHHHHhh
 .hHHHHhhhhhhhhhhhh
 hHHHHhssSSSSSSSSsss
 hHHHHhsSfFFfffffffS
 hHHHHhSfFFFFFFFFFFf
 hHHHhsfFFfffFFFffFf
 hHHhhsfFFFFFFFFFFFf
 hHhsssfFFFFFFFFFFFF
 hhsSfsfFFFFFFFFFFFf
 hhssSsfFFFFFFFFFFFf
 hhhsSsfFFFFFFFFFFFf
 .hhhsSfFFFFFFFFFFfS
 .hhhhsSffffffffffS
 ..hhhhsSSffffffSS
 ....hhhsSSSSSSss
 .......hssssss`);
 for(const [x,wide] of [[hx-3,4],[hx+5,3]]){
  const y=hy+13;
  const blink=(action==='idle'&&i===6)||hit||down;
  if(!blink){
   line(x-1,y,x+wide-1,y,'k');line(x,y-1,x+wide-2,y-1,'d');
   line(x,y+1,x+wide-1,y+1,'k');line(x,y+2,x+wide-1,y+2,'k');
   put(x,y+1,'w');put(x,y+2,'w');put(x+1,y+1,'I');put(x+1,y+2,mage?'v':fox?'y':sword?'v':'c');put(x+2,y+2,mage?'T':fox?'G':'T');
   put(x,y+3,'S');put(x+1,y+3,'s');
  }else line(x,y+1,x+wide-1,y+1,'l');
 }
 put(hx+3,hy+16,'S');line(hx+2,hy+18,hx+3,hy+18,'l');
 line(hx-5,hy+16,hx-4,hy+16,'P');
 if(!tank)stamp(hx-12,hy,`
 .........JJJJjjjj
 .......JJJJjjjjjjjj
 .....JJJJjjjjjjjjjjj
 ....JJJjjjjjjjjjjjjjj
 ...JJjjjjjJJJJjjjjjjjj
 ..jjjjjjJJjjjjjHHjjjjjj
 ..jjjjJJjjjjjjHHjjjjjHjj
 .jjjjjjjjjjjjHHjjjHjjHHj
 .jjHHjjjjjHHHHjjHHHHjjHH
 jjHHjjjjHHHHHjjHHhHHHjjH
 jHHHjjHHHHHhjHHh.hHHHhj
 jHHjjjHHHhhjHhh...hHHh.h
 HHjjHHHHh..hh......hh
 HHjHHHHHh..h
 HhjHHHHh
 hhjHHHhh
 hjjHHhh
 .jHHHhh
 .jHHhh
 .HHHh
 .HHh
 .Hh
 .h`);
 if(fox)stamp(hx-15,hy-6,`
 c.........................c
 cC.......................Cc
 AcC.....................cCc
 AccC...................cCcA
 Aghcc..........cCcc...cCgcA
 .AghcC...ccCCcccccccccCggA
 .AghhcCcCCcccccccccccCghgA
 .AghhcCccccccAAccccccghhgA
 ..AghccccccccccAAAAAAAhgA
 ..AcccccccccccAAAAAAAAgAA
 ..cCccccccccccAAgggAAAAAA
 .cCcccccCCccccccAAAAAAAAcc
 .cCcccCCccccggyyyyyyyyGGAc
 cCcccccAcyyyYggggggggggyyG
 cCcccAAcyGga.............Gg
 ccccAAcyGga
 cccAAAyGg
 ccAAAyGg
 ccAAAyGg
 cAAAyGga
 AAAAyGg
 AAAAyGg
 AAAAyGg
 .AAAyGg
 .aAAyGga
 ..aAAyGga
 ...aAAyyGga
 ....aaAAAa`);
 if(mage){
  stamp(hx-12,hy-7,`
 .........Y
 ........yG
 .......yG
 ......yG
 .....yG..........Y
 .....yG.........yG
 .....yG........yg
 .....GyG......yg
 ......Gyyyyyyyg
 .......gggggg`);
  stamp(hx-14,hy+5,`
 ...y...V
 ..yYy.Vvv
 .GyYyyvTt
 yyYyYyyGgg
 .GyYyyGy
 ..yYy..G
 ...G...y
 ...y...G
 ...g...y
 ..vVv..g
 ..vTt..V
 ...T..vVv
 ......vTt
 .......T`);
 }
 if(sword)stamp(hx-12,hy+8,'...AAccccA\n..cCCcAAAA\n.yyGaaa\n.GgG\n..y\n..G\n..y\n..G\n..c\n.AcA\n.AcA\n.AAa');
 if(tank){
  stamp(hx-13,hy-2,`
 ..........iBBbb
 .......iBBbByybDDb
 .....iBbbDDbYyBDDDbb
 ....iBbbDDDBYyBDDDDDb
 ...iBBbbDDDBYyBDDDDDDb
 ..iBBbbbDDDBYyBDDDDDDDb
 .iBBbbbbDDDBYyBDDDDDDDDb
 .iBbbbbDDDDBYyBDDDDDDDDb
 .BBbbDDDDDbgyygbDDDDDDDb
 BBBbbDDDDgyYccYygDDDDDDbb
 BBbbDgggyyGAccAGyygggDDDbb
 BbbGyYYYGGgaAAagGGYYYyyGgb
 bbyGggggggGyYyYGggggggggGy
 byGgDDdddddgyygdddddDDDDgG
 bygbbDDdddddggddddddDDbbgg
 bGgbBBbDddddddddddddDbbbgg
 bGybbBBbDDddddddddDDbBBbyg
 bGybDDbbccCCccddcCCccDbbyG
 bgybDDDDaaAAAdddAAAaaDbbyG
 bgGbbDDDDdDDDbbbDDDddDbbGg
 .gGbbDDDDBbbbyyybbBDDbBGg
 .bbbDDDbBbDDbyyybDDbBBbb
 .bbDDDDBbDbDbyyybDbDBBbb
 .bDDDDBbDbDDbyyybDDbDBb
 .DDDDBbDbDDDbyyybDDDbDb
 ..DDbbDDDDDDbyyybDDDDb
 ...bbDDDDDDDbyyybDDDb
 .....DDDDDDDbyyybDDd
 .......ddddddgggdd`);
  for(const side of [-1,1])stamp(hx+(side<0?-20:9),hy-5,`
 Y
 Yy
 IYg
 .Iyg
 .IYyg
 .IYYyg
 ..IYYygg
 ..YIYYyygg
 ...YIYYyyyyG
 ...gYIYYyyyG
 ....gYYYYyGg
 ......ggggg`,side>0);
 }
 if(mage){
  stamp(X-12,Y+29,`
 .IIiiBBb............iB
 IIiBBbbbi..........iiB
 IiBBbBBbBi........iiBB
 iBBbbBbBBBi......iiBBB
 BBbbBbBBbBBBi..iiiBBBb
 bbbBBBbbbGGyyyyyGGGGg
 .bBBbbbyyyGtVvTgggg
 ..bBbbggggGvvTtG
 ..........gyTTyg
 ...........gyyg
 ............G`);
 }
 // Weapon cels pivot around the visible hand.
 const gx=gripX,gy=gripY+1;
 if(sword){
  const angle=(active?beat.blade[i]:19)*Math.PI/180;
  const dx=Math.cos(angle),dy=Math.sin(angle);
  const u=gx+Math.round(7*dx),v=gy+Math.round(7*dy);
  const endX=gx+Math.round(34*dx),endY=gy+Math.round(34*dy);
  rod(gx-Math.round(6*dx),gy-Math.round(6*dy),u,v,'a',1);
  for(let q=-5;q<8;q+=3)put(gx+Math.round(q*dx),gy+Math.round(q*dy),'y');
  rod(u,v,endX,endY,'B',1);line(u,v,endX,endY,'i');
  const nx=-Math.round(dy),ny=Math.round(dx);
  line(u+nx,v+ny,endX+nx,endY+ny,'I');
  line(endX,endY,endX+Math.round(2*dx),endY+Math.round(2*dy),'I');
  const ax=Math.round(dx*4),ay=Math.round(dy*4);
  rod(u-ay,v+ax,u+ay,v-ax,'G',1);line(u-ay+1,v+ax,u+ay+1,v-ax,'Y');
 }else if(mage){
  const tilt=active?beat.staff[i]:2;
  const x=handX+tilt,y=handY-Math.round(Math.sqrt(445-tilt*tilt));
  const butt=handX-Math.round(tilt*.85),bottom=handY+Math.round((handY-y)*.82);
  rod(butt,bottom,x,y,'g',1);
  line(butt+1,bottom,x+1,y,'y');
  stamp(x-6,y-7,`
 ......V
 .....Vvv
 ....VVvvT
 Y...VvvTT...Y
 Yy..vvTTt..yY
 .Yy..vTT..yY
 .GYy..t..yYG
 ..GYy...yYG
 ...GyyyyyG
 ....GGyGG
 .....gYg
 ....TvvTt
 .....vTt
 .....Gyg`);
 }else if(fox){
  const x=handX+3,y=handY;
  const nock=x-7-draw,ny=y+Math.round(aim*(7+draw)/24);
  for(const sign of [-1,1]){
   const ex=x-4+Math.round(sign*aim*.75),ey=y+sign*18;
   const arc=x+3+Math.round(sign*aim*.375);
   line(ex,ey,nock,ny,'i');
   rod(x,y,arc,y+sign*9,'G',1);rod(arc,y+sign*9,ex,ey,'L',1);
   line(arc+1,y+sign*9,ex,ey,'y');
   put(ex,ey,'Y');
  }
  if(!active||i<beat.impact||i===7){
   for(const offset of stage===2&&i>0&&i<beat.impact?[-5,0,5]:[0]){
    const tip=y-Math.round(aim*7/24)+offset;
    line(nock,ny,x+7,tip,'G');stamp(x+6,tip-2,'B\nii\nIii\nii\nB');
   }
  }
  if(active)stamp(gripX-3,gripY-2,'..fSS\n.fFfSs\n.SffSs\n..ss');
 }else{
  const [dx,dy]=active?beat.hammer[i]:[22,3+wave];
  const tx=gx+dx,ty=Math.max(11,gy+dy);
  const bx=gx-Math.round(dx*.32),by=gy-Math.round(dy*.32);
  rod(bx,by,tx,ty,'l',2);line(bx,by-1,tx,ty-1,'G');
  stamp(tx-6,ty-9,`
 .iIiiBBbGGbbBBiii
 iBBbbDDbYYbDDDbbBB
 iBbbDDDbYYbDDDDbbB
 iBbbDDDbYYbDDDDbbB
 iBbDDDgyYYygDDDbbB
 iBbDDgyYYYYygDDbbB
 iBbDgyYYccYYygDbbB
 iBbDgyYcCCcYygDbbB
 iBbDgyYcAAcYygDbbB
 iBbDgyYYaaYYygDbbB
 iBbDDgyYYYYygDDbbB
 iBbDDDgyYYygDDDbbB
 iBbbDDDbYYbDDDDbbB
 iBBbbDDbYYbDDDbbBB
 .BbbbbbbGGbbbbbbB
 ..DDDDDDggDDDDDD`);
 }
 if(mage||fox)stamp(handX-2,handY-2,'..sSSs\n.fFffs\n.SffSs\n..SSs');
 if(!mage&&!fox)stamp(gx-3,gy-2,'..iBBb\n.iBBbbD\n.BBbbDD\n.bbDDdd\n..dddd');
 if(down&&i>3){
  stamp(X-10,57,'..iBBbb\n.iBBbbDD\n.BbbDDDD\n.bbDDDDD\n.bDDDDdd\n.GyyGGgg\n..ggggg');
 }
 return board.map(r=>r.join(''));
}
const actions={idle:7,walk:12,attack:beats[0].fps,hit:13,kneel:10,attack2:beats[1].fps,attack3:beats[2].fps};
const names=Object.keys(actions);
function compile(rows,pal,path){
 const r=spawnSync(root+(process.platform === 'win32' ? 'ff.exe' : 'ff'),['sprite','-','--out',out+path],{input:JSON.stringify({rows,palette:pal}),encoding:'utf8'});
 if(r.status!==0)throw Error(r.stderr+r.stdout);
}
const roster=[];
for(const [id,label,role] of cast){
 const pal={};
 for(const [k,v] of Object.entries(palette)){
  if(k.length===1||k[0]===id[0])pal[k.at(-1)]='#'+v;
 }
 const rows=[];
 for(const act of names){
  const frames=Array.from({length:8},(_,i)=>sprite(id,act,i));
  for(let y=0;y<H;y++)rows.push(frames.map(a=>a[y]).join(''));
 }
 const sheet=id+'.png';
 compile(rows,pal,sheet);
 roster.push({id,label,role,sheet,moves:moves[id]});
}
const meta={frame:[W,H],foot,roster,combo,animations:Object.fromEntries(names.map((a,row)=>[a,{row,frames:8,fps:actions[a],loop:row<2}]))};
combo.forEach((key,i)=>{meta.animations[key].impactFrame=beats[i].impact});
writeFileSync(out+'party.json',JSON.stringify(meta,null,2));
const page=readFileSync(new URL('preview.html',import.meta.url),'utf8');
writeFileSync(out+'index.html',page.replace('/*PARTY*/',JSON.stringify(meta)));
