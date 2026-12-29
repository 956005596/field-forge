import {mkdirSync,writeFileSync,readFileSync} from 'node:fs';
import {execFileSync} from 'node:child_process';
import {fileURLToPath,pathToFileURL} from 'node:url';
import {resolve,join} from 'node:path';
import {decodeAtlas} from '../tests/support/atlas.mjs';

const ff=fileURLToPath(new URL(process.platform === 'win32' ? '../ff.exe' : '../ff',import.meta.url));
const [source,destination,selected]=process.argv.slice(2);
if(!source||!destination)throw Error('node tools/design-study.mjs <module.mjs> <directory> [selected-id]');
const study=await import(pathToFileURL(resolve(source)));
const dir=resolve(destination);
mkdirSync(dir,{recursive:true});
const file=name=>join(dir,name);
const save=(name,data)=>writeFileSync(file(name),JSON.stringify(data,null,2)+'\n');
const run=(args,input)=>JSON.parse(execFileSync(ff,args,{input,encoding:'utf8'}));
const views=study.views??[26,85];
if(!views.length||!views.every(Number.isFinite))throw Error('invalid view angles');
const size=128;
function render(name,model,angle,side,options=[]){
 const png=file(name+'.png');
 const report=run(['render','-','--out',png,'--size',side+'x'+side,'--az',String(angle),'--no-gpu',...options],JSON.stringify(model));
 if(report.touches_edge||!report.content_xywh[2])throw Error(name+' clipped or empty');
 return report;
}
function mask(name){
 const {rgba,w,h}=decodeAtlas(file(name+'.png'));
 return Array.from({length:h},(_,y)=>Array.from({length:w},(_,x)=>rgba[(y*w+x)*4+3]>127?'X':'.').join(''));
}
function sprite(name,rows){
 run(['sprite','-','--out',file(name+'.png')],JSON.stringify({palette:{X:'#142032',G:'#98aaba',B:'#e7edf1'},rows}));
}
function compare(a,b){
 let common=0,total=0;
 for(let y=0;y<a.length;y++)for(let x=0;x<a[y].length;x++){
  if(a[y][x]==='X'||b[y][x]==='X')total++;
  if(a[y][x]==='X'&&b[y][x]==='X')common++;
 }
 return Number((common/total).toFixed(4));
}
const ids=study.candidates.map(c=>c.id);
if(!ids.length||new Set(ids).size!==ids.length||ids.some(id=>!/^[a-z][a-z0-9_-]*$/.test(id)))throw Error('invalid candidate IDs');
if(selected){
 const prior=JSON.parse(readFileSync(file('study.json')));
 if(prior.similar?.length)throw Error('Revise similar drafts before selecting one');
 if(JSON.stringify(prior.views)!==JSON.stringify(views))throw Error('view settings changed, rerun drafts');
 if(!ids.includes(selected))throw Error('unknown selection');
 const draft=JSON.parse(readFileSync(file(selected+'.ff.json')));
 const expected=study.candidates.find(c=>c.id===selected).model;
 if(JSON.stringify(expected)!==JSON.stringify(draft))throw Error('candidate changed, rerun drafts');
 const model=study.refine(structuredClone(draft),selected);
 if(JSON.stringify(draft.camera)!==JSON.stringify(model.camera))throw Error('camera changed');
 const locked=study.lockedParts??[];
 for(const id of locked){
  const original=draft.parts.find(p=>p.id===id);
  const target=model.parts.find(p=>p.id===id);
  if(!original||JSON.stringify(original)!==JSON.stringify(target))throw Error('locked part changed: '+id);
 }
 save('final.ff.json',model);
 const checks=views.map((angle,j)=>{
  const name='final-'+j;
  const original=mask(selected+'-'+j);
  const report=render(name,model,angle,size);
  const overlap=compare(original,mask(name));
  if(overlap<(study.minOverlap??0))throw Error('silhouette drift at '+angle+' degrees: '+overlap);
  return {angle,overlap,visible:report.parts.map(p=>[p.id,p.visible_px])};
 });
 const final=render('final',model,views[0],768,['--channels','all']);
 render('pixel',model,views[0],size,['--pixel']);
 save('selection.json',{selected,locked,checks,final});
 console.log(JSON.stringify({selected,checks}));
}else{
 const masks=[],results=[];
 for(const candidate of study.candidates){
  const {id,model}=candidate;
  if(!model.camera?.target||!model.camera?.ortho_height||
     JSON.stringify(model.camera)!==JSON.stringify(study.candidates[0].model.camera))
   throw Error('all drafts need the same fixed camera');
  save(id+'.ff.json',model);
  const shots=views.map((angle,j)=>render(id+'-'+j,model,angle,size));
  masks.push(views.map((_,j)=>mask(id+'-'+j)));
  results.push({id,brief:candidate.brief,shots});
 }
 const rows=[];
 for(let v=0;v<views.length;v++)for(let y=0;y<size;y++){
  rows.push(masks.map(m=>m[v][y].replaceAll('.','B')).join('GG'));
 }
 sprite('silhouettes',rows);
 const pairs=[];
 for(let a=0;a<ids.length;a++)for(let b=a+1;b<ids.length;b++){
  pairs.push({a:ids[a],b:ids[b],overlap:views.map((_,v)=>compare(masks[a][v],masks[b][v]))});
 }
 const similar=pairs.filter(pair=>pair.overlap.every(value=>value>(study.maxDraftOverlap??1)));
 save('study.json',{views,results,pairs,similar});
 if(similar.length)throw Error('Drafts too similar across all views: '+JSON.stringify(similar));
 console.log(JSON.stringify({ids,pairs}));
}
