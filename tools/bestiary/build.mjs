import {writeFileSync,mkdirSync} from 'node:fs';
import {join} from 'node:path';
import {root,file,bake,battlePage} from '../dragon-battle/poses.mjs';
import {roster} from './roster.mjs';

const dir=join(root,'previews/creatures/bestiary');
mkdirSync(dir,{recursive:true});
const cards=[];
for(const [i,boss] of roster.entries()){
  const {assets,small,sizes}=bake(boss.id,{thumbnails:true});
  const profile={...boss,next:roster[(i+1)%roster.length].id};
  writeFileSync(join(dir,boss.id+'.html'),battlePage(assets,profile));
  cards.push({...boss,clips:small});
  console.log(boss.id,sizes);
}
writeFileSync(join(dir,'index.html'),file('tools/bestiary/gallery.html')
  .replace('/*cards*/',()=>JSON.stringify(cards)));
