import {execFileSync} from 'node:child_process';
import {mkdtempSync,readFileSync,rmSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';

export const root=fileURLToPath(new URL('../../',import.meta.url));
export const file=path=>readFileSync(join(root,path),'utf8');
export const keys={idle:[0,5,10,15,20,26,28,34],attack:[0,3,6,8,9,10,11,12,15,17,19,23]};

// The gallery thumbnails need no normals or wear. Keep the three full passes
// in the individual encounter files so only the selected enemy is loaded.
export function bake(id,{thumbnails=false}={}){
  const recipe=join(root,'blueprints/creatures',id+'.ff.json');
  const src=JSON.parse(readFileSync(recipe,'utf8'));
  const temp=mkdtempSync(join(tmpdir(),'ff-battle-'));
  const sizes={color:0,surface:0,wear:0},assets={},small={};
  function encode(key,q,thumb=false){
    const data=execFileSync('cwebp',['-quiet','-q',String(q),...(thumb?['-resize','300','240']:[]),
      join(temp,key+'.png'),'-o','-']);
    if(!thumb)sizes[key]+=data.length;
    return 'data:image/webp;base64,'+data.toString('base64');
  }
  try{
    for(const [action,indices] of Object.entries(keys)){
      const {fps,frames:span,impact_frame:impact}=src.animations[action];
      if(impact!=null&&!indices.includes(impact))throw Error('Missing impact pose for '+id);
      if(thumbnails)small[action]={fps,span,frames:[]};
      assets[action]={fps,span,poses:indices.map(index=>{
        const r=JSON.parse(execFileSync(join(root,process.platform === 'win32' ? 'ff.exe' : 'ff'),['creature',recipe,'--anim',action,'--frame',String(index),'--size','480',
          '--out',join(temp,'color.png'),'--surface',join(temp,'surface.png'),'--wear',join(temp,'wear.png')]));
        if(r.touches_edge||r.wear_format!=='fracture_erosion_order_v1'||r.surface_format!=='normal_xy_finish_v1')
          throw Error('Bad creature export at '+id+' '+action+index);
        if(thumbnails)small[action].frames.push({index,url:encode('color',84,true)});
        return {index,action,foot:r.foot_anchor_px,sockets:r.poses[0].sockets,
          color:encode('color',84),surface:encode('surface',92),wear:encode('wear',88)};
      })};
    }
    return {assets,sizes,small};
  }finally{rmSync(temp,{recursive:true,force:true})}
}
export function battlePage(assets,boss=null){
  return file('tools/dragon-battle/stage.html')
    .replace('/*runtime*/',()=>['previews/creatures/dragon/daylight.js','runtime/creature-damage.js'].map(file).join('\n'))
    .replace('/*poses*/',()=>JSON.stringify(assets))
    .replace('/*profile*/',()=>JSON.stringify(boss))
    .replace('/*scene*/',()=>file('tools/dragon-battle/scene.js'));
}
