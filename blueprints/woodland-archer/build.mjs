import {tmpdir} from 'node:os';
import {spawnSync} from 'node:child_process';
import {fileURLToPath} from 'node:url';
import {mkdirSync,writeFileSync,mkdtempSync,rmSync} from 'node:fs';

const root=fileURLToPath(new URL('../../',import.meta.url)),out=root+'previews/woodland-archer/';
mkdirSync(out,{recursive:true});
const colors={
 k:'201c24',d:'302733',n:'433443',l:'614447',b:'804e40',r:'a46344',R:'c68153',h:'e3a66a',
 s:'a26149',t:'d58a58',u:'f6b87a',v:'ffda9e',w:'fff0c9',
 a:'242331',A:'343443',m:'4a495a',M:'696677',S:'9795a1',W:'d6d4c8',
 o:'41302b',g:'63442f',G:'946337',y:'c7924b',Y:'f5d387',
 p:'404042',P:'68635c',j:'afa58a',J:'e2d5ae'
};
const palette=Object.fromEntries(Object.entries(colors).map(([key,c])=>[key,'#'+c]));
function png(name,rows){
 const r=spawnSync(root+(process.platform === 'win32' ? 'ff.exe' : 'ff'),['sprite','-','--out',out+name+'.png'],{input:JSON.stringify({palette,rows}),encoding:'utf8',maxBuffer:8<<20});
 if(r.status!==0)throw Error(r.stdout+r.stderr);
}
function grid(w,h){
 const cells=Array.from({length:h},()=>Array(w).fill('.'));
 function put(x,y,c){
  if(c==='.'||c===' ')return;
  if(!palette[c]||!cells[y]||x<0||x>=w)throw Error([x,y,c].join(','));
  cells[y][x]=c;
 }
 function stamp(x,y,art){art.trim().split('\n').forEach((row,j)=>[...row].forEach((c,i)=>put(i+x,j+y,c)))}
 function line(x,y,x1,y1,c){
  const steps=Math.max(Math.abs(x1-x),Math.abs(y1-y),1);
  for(let i=0;i<=steps;i++)put(Math.round(x+(x1-x)*i/steps),Math.round(y+(y1-y)*i/steps),c)
 }
 return {put,line,stamp,rows:()=>cells.map(row=>row.join(''))}
}
const W=48,H=56;
function archer(dy=0,blink=false){
 const {stamp,line,rows}=grid(W,H);
 // Boots remain planted. The far knee points forward under the bow.
 stamp(7,31,`
......kkkkkkkkkkkk
.....kmmAAAaaAmmAAkk
....kmMAAAaaakAAmMAAk
...kAmAAaakkkaAAAmMAAk
...kAAaaak...kaAAammAk
..kAAAaak.....kaaAaAAk
..kmAAak.......kaaakk
..kAmAAk.......kgGGok
..kaAAak.......koook
..kgoook.......kgoogk
.kgggok........kgogok
.kloook........kdoook
.kodok.........kdoook
.kggok........kggGGok
.kgoook.......kooggoook
kgGgokk.......kooogggYgk
koookk........kkkooooook
kkkk.............kkkkkk
`);
 // Back quiver and feathered shafts.
 const draw=(x,y,art)=>stamp(x,y+dy,art);
 line(6,12+dy,16,20+dy,'p');line(8,12+dy,18,20+dy,'j');
 line(7,18+dy,13,23+dy,'P');
 draw(5,11,`
.Jjj
..PPj
...PP
....P
`);
 draw(4,18,`
...p...kkk
...P..kggokk
...j.kGokgok
....kGooogok
...kgooogok
..kgooggok
.kGggggok
kGGooook
kgoookk
.kkkk
`);
 // Tunic, elbow and belt.
 draw(9,18,`
.....kkkkkkkkkk
...kkAnllldddoakk
..knnllbsllldaaAk
.kllbsststndAMmmAk
klbsutuuslnakAmmAk
klsutuuslnakdaAAAk
knsttsnnddaalagAAak
kntslnaAAAmlsllaAak
.klbnkAmAaakltlAAak
.kllnkAAaaddnbsAAak
knddnkAaaaAAnlbAAk
kaamAkAamAAaanblak
kAmMAkAaaaaaaanlk
.kaAAkggGoookgggk
..kaakkooggYYGookk
..kkkAAAaaakkkkkAk
..kAAmmAaaakaaaAAkk
..kAmMMmaaak.kkk
..kaMWMmAak
...kAMmaak
....kkkak
`);
 draw(6,26,`
....kk
...kAnk
..kAmmk
.kaAMak
.kmagok
kAagGGk
kagGok
kookk
.kk
`);
 // Far arm, glove and the nocked arrow, pitched down in the resting pose.
 draw(24,23,`
.kkk
klsbk
kltusk
.knsutkk
..knusgok
...koGgok
....koook
.....kkk
`);
 draw(12,21,`
...kk
.kkssk
kltutsk
klsttsk
.knlbbkk
..kdnmmkk
...kAAMmkk
....kkAogGk
......kGggkk
.......koossk
........kltuk
.........kkk
`);
 // Head silhouette and individually placed locks.
 draw(10,3,`
........kkkkk
......kkllbrbkk
....kkllbbbrRrbk
...klbbbrRbrrhRbk
..knlbrhRrrbrRhrk
...kdlbbrrRrbrrRbk
..knlbblbbRRrbrRrk
.kdlrRrblbbrRrbrRbk
..kdlnlbblbbRRrbrRk
.knnddnnlbblrRhrbRbk
..kdnllldnllbrRhtRrk
.kdanstsnndnllrRhubk
..kdnuvusllnnltbRuvk
...klsttulbbnulttuuk
...kdnslstlnutskkktk
....knddllsvuwvkkutk
.....kkdnsutvuwuvvk
......knllstuuuvvtk
.......kdnnbtusstk
........kakkkllkk
.........kAAakk
`);
 if(blink)draw(23,17,`
ussbbtu
utkkktu
`);
 draw(16,21,`
.kdnllkk
kAmAannnkk
.kaAmMMAmk
..kAAaAMk
...kkaak
`);
 // The string sits behind the grip. Filigree stays on the outside of the stave.
 line(34,16+dy,22,28+dy,'j');line(22,28+dy,22,44+dy,'P');
 draw(21,15,`
............kkkk
............kYGk
............kogk
............koGk
.............kgGk
.............koGk
..............koGk
..............koGk
..............kogk
.............kogk
.............kogk
............kogGk
............kgGok
...........koGok
..........koGok
..........kGgk
.........kgok
.........kgok
........kgGk
.......koGok
......koGok
.....koGok
....koGok
...koGok
..koGok
..kGok
.kGok
kggk
kGok
.kkk
..kYk
...kk
`);
 draw(27,27,`
...kkk
..kGggk
.koltuk
.kgttsk
..kosk
...kk
`);
 line(18,27+dy,37,35+dy,'k');line(18,26+dy,37,34+dy,'G');
 draw(34,32,`
.kkk
kJjjkk
.kjJJjk
.kpPPJJk
..kkkppk
.....kkk
`);
 draw(20,26,`
.kkk
kggok
kGtsk
.kutsk
..ksk
...k
`);
 return rows()
}
const idle=archer();
const zoom=(rows,n)=>rows.flatMap(r=>Array(n).fill([...r].map(c=>c.repeat(n)).join('')));
png('archer',idle);png('large',zoom(idle,8));
const land=['c8c8d5','d5d3d7','e5dcd2','f1e4cf','a8acb0','919c9d','778784','616e68','4e5a56','393e40','302f36','545443','77734f','a09260','c6ac73','e3c48e','757076','938686','b19c8e','cdb49a','ead0a5','5d5960','4f4952','38333d'];
const terrainKeys='0123456789!$%&()*+,-/:;=';
land.forEach((c,i)=>palette[terrainKeys[i]]='#'+c);
function landscape(){
 const {put,line,rows}=grid(120,72);
 let seed=89;
 const rand=n=>{seed=seed*16807%2147483647;return Math.floor(seed*n/2147483647)};
 const band=(x,y,w,c)=>{for(let i=x;i<x+w;i++)if(i>=0&&i<120)put(i,y,terrainKeys[c])};
 for(let y=0;y<72;y++)band(0,y,120,y<9?0:y<20?1:y<29?2:3);
 for(let i=0;i<14;i++)band(rand(120),rand(21)+5,5+rand(21),2);
 for(let j=0;j<3;j++)for(let x=0;x<120;x++){
  let h=Math.round(24+j*7+5*Math.sin(x*.07+j*.9)+3*Math.sin(x*.15+j*2)+rand(3));
  for(let y=h;y<=53;y++)put(x,y,terrainKeys[4+j]);
 }
 function pine(x,y,h,c){
  for(let i=0;i<h;i++){
   let w=Math.floor(i*.24*(.7+.1*(i%5))+(i>5?rand(2):0));
   band(x-w,y+i,w*2+1,c);
  }
 }
 for(let i=0;i<26;i++)pine(rand(120),22+rand(15),14+rand(10),6);
 for(const x of [1,9,17,29,89,96,108,115]){
  let y=9+rand(22);pine(x,y,51-y,7);
 }
 for(let x=0;x<120;x++){
  for(let y=43+rand(4);y<72;y++){
   const rim=Math.abs(x-60)*.09;
   let k=y<50+rim?8:y<53+rim?11:y<55+rim?12:y<61?16:y<65?17:18;
   put(x,y,terrainKeys[k]);
  }
 }
 for(let i=0;i<145;i++){
  const x=rand(120),y=48+Math.floor(Math.abs(x-60)*.1)+rand(8);
  band(x,y,rand(6)+1,y>53?12+rand(3):7+rand(2))
 }
 for(let i=0;i<66;i++){
  const x=rand(120),y=58+rand(14);
  band(x,y,1+rand(6),y>65?17+rand(4):16+rand(3))
 }
 for(const x of [0,118]){
  for(let j=0;j<48;j++){
   const a=x===0?rand(24):x-rand(24),y=54+rand(14);
   line(a,y,Math.max(0,Math.min(119,a+rand(6)-3)),y-2-rand(6),terrainKeys[8+rand(2)]);
   band(a,y,rand(6)+1,rand(4)+9);
  }
 }
 for(let j=-3;j<=3;j++){
  const r=Math.round(21*Math.sqrt(1-j*j/10));
  band(57-r,59+j,2*r,Math.abs(j)===3?21:22);
 }
 band(42,59,28,23);
 return rows();
}
const bg=landscape();
function scene(sprite){
 const result=bg.map(row=>[...row]);
 sprite.forEach((r,y)=>[...r].forEach((v,x)=>{if(v!=='.')result[11+y][34+x]=v}));
 return result.map(r=>r.join(''))
}
png('forest',zoom(scene(idle),6));
const frames=[idle,archer(1),archer(1,true),archer(1),idle,archer(-1)];
const durations=[400,320,100,280,400,500];
png('idle',idle.map((_,y)=>frames.map(f=>f[y]).join('')));
writeFileSync(out+'idle.json',JSON.stringify({image:'idle.png',size:[W,H],anchor:[19,48],durationsMs:durations},null,2));
const scratch=mkdtempSync(tmpdir()+'/archer-');
const paths=frames.map((f,i)=>{
 const file=scratch+'/'+i+'.png';
 const r=spawnSync(root+(process.platform === 'win32' ? 'ff.exe' : 'ff'),['sprite','-','--out',file],{input:JSON.stringify({palette,rows:zoom(scene(f),6)})});
 if(r.status!==0)throw Error(r.stderr);
 return file;
});
writeFileSync(scratch+'/list.txt',paths.map((file,i)=>"file '"+file+"'\noption framerate 100\nduration "+durations[i]/1000+'\n').join('')+"file '"+paths[0]+"'\noption framerate 100\n");
const gif=spawnSync('ffmpeg',['-loglevel','error','-y','-f','concat','-safe','0','-i',scratch+'/list.txt','-filter_complex','[0:v]split[a][b];[a]palettegen[p];[b][p]paletteuse=dither=none','-fps_mode','vfr','-loop','0',out+'idle.gif']);
if(gif.status!==0)throw Error(gif.error||gif.stderr);
rmSync(scratch,{recursive:true});
