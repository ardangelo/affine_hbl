// Exercise the WebAssembly embedded in the standalone page with the same
// per-tic keys used in the cartridge recordings.
import {readFileSync} from 'node:fs';
import assert from 'node:assert/strict';
const page=readFileSync('build/shop/LastCopy.html','utf8');
const bytes=Buffer.from(page.match(/atob\('([^']+)'\)/)[1],'base64');
const {instance}=await WebAssembly.instantiate(bytes);
const g=instance.exports;
g._initialize();
const keys={'-':0,Left:1,Right:2,Down:4,A:8,B:16,Up:32,L:64,R:128};
const s=new Int32Array(g.memory.buffer,g.readStatus(),36);

function replay(file,check) {
  const [start,...route]=JSON.parse(readFileSync('trials/cover/'+file+'.json','utf8'));
  assert.deepEqual(start,['Start',1]);
  g.restart();
  assert.equal(g.readCover()&3,0);
  assert.equal(s[35],0);
  let tic=0;
  for (const [name,count] of route) {
    const buttons=name.split('+').reduce((b,k)=>{
      assert(Object.hasOwn(keys,k),k);
      return b|keys[k];
    },256);
    for (let n=0;n<count;++n) {
      g.advance(buttons);
      g.paint();
      assert.equal(s[10],++tic);
      assert.equal(s[11]+s[12]+s[13],0);
      assert(s[1]>=1);
      check(tic,g.readCover(),g.readCoverPose());
    }
  }
  console.log(file,'passed',tic,'tics');
  return tic;
}

const poses=new Map([
  [7,24],[8,17],[64,29],[65,30],  // left low, blind, aim and shot
  [135,12],[136,5],[154,26],[155,27],
  [273,1],[295,13],[322,1]         // jamb, opposite jamb and back
]);
assert.equal(replay('route',(tic,c,pose)=>{
  if (poses.has(tic)) assert.equal(pose,poses.get(tic),'cover pose at '+tic);
  if (tic===1) assert.equal(c&3,1);
  if (tic===8 || tic===136) assert.equal(s[8],-1);
  if (tic===75) assert.equal(s[17],0);
  if (tic===174) assert.equal(s[31],2);
  if (tic>=273 && tic<=281) assert.equal(c&19,2);
  if (tic===282) assert.equal(c&19,19);
  if (tic>=295 && tic<=303) assert.equal(c&19,3);
  if (tic===304) assert.equal(c&19,18);
  if (tic>=322) assert.equal(c&19,tic===322 ? 2 : 0);
  if (tic>=155) assert.equal(s[9],5,'unexpected shot at '+tic);
}),327);

const crawl=[0,1,7,6,5,4,3,2];
assert.equal(replay('recovery',(tic,c,pose)=>{
  if ([52,160,268].includes(tic)) {
    assert.equal(s[6],10);
    assert.equal(s[1],tic===52 ? 2 : 1);
  }
  if (tic===268) assert.equal(pose,11);
  if (tic>=268 && tic<=362) assert(c&32);
  if (tic>=275 && tic<=338) {
    const direction=crawl[(tic-275)>>3];
    assert.equal((pose-31)>>2,direction,'crawl at '+tic);
  }
  if (tic===346) {
    assert.equal(s[3],1,'the rail blocks ground fire');
    assert.equal(s[9],0);
  }
  if (tic===363) assert.equal(c&99,65);
  if (tic===458) {
    assert.equal(c&99,1);
    assert.equal(s[1],3);
  }
}),458);
