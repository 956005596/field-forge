import {writeFileSync,mkdirSync} from 'node:fs';
import {join} from 'node:path';
import {root,bake,battlePage} from './poses.mjs';
const dir=join(root,'previews/creatures/dragon-battle');
const {assets,sizes}=bake('ember_dragon');
const html=battlePage(assets);
mkdirSync(dir,{recursive:true});
writeFileSync(join(dir,'index.html'),html);
console.log({bytes:sizes,standalone:Buffer.byteLength(html)});
