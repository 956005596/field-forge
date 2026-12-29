// Native FF makes the alpha masters. Only this optional web packager uses cwebp.
import {execFileSync} from 'node:child_process';
import {statSync,writeFileSync,mkdtempSync,renameSync,rmSync,mkdirSync} from 'node:fs';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';

const root=fileURLToPath(new URL('../',import.meta.url));
const species=process.argv[2]??'wolf';
if(!['wolf','dragon'].includes(species))throw Error('Expected wolf or dragon');
const dragon=species==='dragon';
const dir=join(root,'previews/creatures',dragon?'dragon':'motion');
const masters=join(dir,dragon?'../dragon-atlas':'../atlas');
const bp=join(root,'blueprints/creatures',dragon?'ember_dragon.ff.json':'silver_moon.ff.json');
mkdirSync(masters,{recursive:true});
const temp=mkdtempSync(join(dir,'.export-'));

function webPages(name,c,normal=false){
  const pages=[],input=join(temp,name+'.png');
  // Keep cell boundaries exact. Try two rows first, split only where needed.
  for(let y=0;y<c.height;){
    let rows=Math.min(2,(c.height-y)/c.frame_height);
    const file=name+'-'+pages.length+'.webp',out=join(temp,file);
    for(;;){
      execFileSync('cwebp',['-quiet','-q',normal?'92':'84','-crop','0',String(y),String(c.width),
        String(rows*c.frame_height),input,'-o',out]);
      if(statSync(out).size<=480000)break;
      if(--rows===0)throw Error('One row exceeds web budget for '+name);
    }
    pages.push({file,rows});
    y+=rows*c.frame_height;
  }
  return pages;
}
try {
  const clips={};
  for(const name of ['idle','attack','hit']){
    const file=join(temp,name+'.png');
    const report=JSON.parse(execFileSync(join(root,process.platform === 'win32' ? 'ff.exe' : 'ff'),['creature',bp,'--anim',name,
      '--size','480','--out',file,...(dragon?['--surface',join(temp,name+'-surface.png')]:[])],{encoding:'utf8'}));
    if(report.touches_edge)throw Error('Clipped '+name);
    const {render_ms,png_ms,...metadata}=report;
    clips[name]={...metadata,pages:webPages(name,metadata)};
    if(dragon)clips[name].surfaces=webPages(name+'-surface',metadata,true);
    writeFileSync(join(temp,name+'.json'),JSON.stringify(metadata)+'\n');
    console.log(name,report.frames,render_ms,png_ms);
  }
  writeFileSync(join(temp,'clips.js'),'window.clips='+JSON.stringify(clips)+';\n');
  for(const [name,clip] of Object.entries(clips)){
    for(const ext of ['png','json'])renameSync(join(temp,name+'.'+ext),join(masters,name+'.'+ext));
    if(dragon)renameSync(join(temp,name+'-surface.png'),join(masters,name+'-surface.png'));
    for(const {file} of [...clip.pages,...clip.surfaces??[]])renameSync(join(temp,file),join(dir,file));
  }
  renameSync(join(temp,'clips.js'),join(dir,'clips.js'));
}finally{rmSync(temp,{recursive:true,force:true});}
