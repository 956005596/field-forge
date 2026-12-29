import {test} from 'node:test';
import assert from 'node:assert/strict';
import damage from '../runtime/creature-damage.js';

test('1000 individual attacks occupy ten seconds, including the lethal critical',()=>{
  const fight=damage.encounter();
  let sum=0,labels=0,groups=0,critical=0;
  for(let i=0;i<=1000;i++){
    const state=fight.sample(fight.lead+i/100);
    assert.equal(state.count,i);
    if(i%fight.group===0&&i>0){
      const recent=state.events[0];
      sum+=recent.value;labels+=recent.label;groups++;critical+=+recent.crit;
      assert.equal(state.hp,state.max-sum);
      assert.ok(state.events.length<=7);
    }
  }
  assert.equal(sum,11000000);
  assert.equal(labels,sum);
  assert.equal(groups,100);
  assert.equal(critical,10);
  assert.equal(fight.sample(fight.death-.001).count,999);
  assert.equal(fight.sample(fight.death).hp,0);
  assert.equal(fight.sample(fight.end).events.length,0);
});
test('damage, rupture and dissolution are deterministic during seeks and playback',()=>{
  const fight=damage.encounter();
  const targets=[0,5.45,8.15,10.32,12.08,14.1];
  assert.deepEqual(targets.map(t=>fight.sample(t).stage),[0,1,2,3,4,5]);
  for(const fps of [12,24,60,120]){
    let prev=fight.sample(0);
    for(let i=1;i<=fps*15;i++){
      const s=fight.sample(i/fps);
      assert.ok(s.hp<=prev.hp&&s.stage>=prev.stage&&s.dissolve>=prev.dissolve);
      if(s.dissolve>0)assert.equal(s.hp,0);
      prev=s;
    }
    assert.equal(prev.dissolve,1);
    assert.equal(prev.count,1000);
    assert.deepEqual(fight.sample(0),fight.sample(-1));
  }
  assert.throws(()=>damage.encounter({rate:0}));
  assert.throws(()=>damage.encounter({hits:-1}));
});
