// Check the actual binary embedded in the offline page against the native render probe.
import { readFileSync } from 'node:fs';
import assert from 'node:assert/strict';
const dir = new URL('../../build/shop/', import.meta.url);
const read = file => readFileSync(new URL(file, dir));
const base64 = read('LastCopy.html').toString().match(/atob\('([^']+)'\)/)[1];
const { instance } = await WebAssembly.instantiate(Buffer.from(base64, 'base64'));
const game = instance.exports;
game._initialize();
game.restart();
function step(keys, count) {
  for (let i = 0; i < count; ++i) game.advance(keys);
}
function compare(name) {
  const start = game.paint();
  assert(Buffer.from(game.memory.buffer, start, 240*160*4).equals(read(name + '.rgba')), name);
}
compare('spawn');
step(1,12);
step(8,1);
step(0,43);
compare('blocked');
const contacts = new Int32Array(game.memory.buffer,game.readContacts(),11);
assert.equal(contacts[4],1);
assert.notEqual(contacts[3],69);
step(128,4);
compare('raise');
step(128,4);
compare('aligned');
const target = new Int32Array(game.memory.buffer,game.readStatus(),36);
game.readContacts();
assert.equal(target[8],0);
assert(Math.abs(contacts[0]-target[15])<16 && Math.abs(contacts[1]-target[16])<18);
step(136,1);
compare('fire');
step(128,9); step(136,1);
step(8,4);
step(144,1);
step(128,9);
compare('reload');
step(2,40);
step(0,2);
assert.equal(target[2],15);
step(40,10);
compare('vault');
step(0,10);
step(32,4);
compare('walk');
step(96,6);
compare('run');
step(96,8);
step(18,1);
step(0,7);
step(96,6);
step(0,7);
compare('portal');
step(96,12);
step(2,13);
step(8,1);
step(0,36);
compare('second');
step(128,8);
step(136,1); step(128,9); step(136,1);
step(1,24);
step(144,1);
step(0,51);
assert.equal(target[2],15);
step(128,8);
step(136,1); step(128,9); step(136,1); step(128,9); step(136,1);
const stats = new Int32Array(game.memory.buffer, game.readStatus(), 38);
assert.equal(stats[0], 4);
assert.equal(stats[1], 3);
assert.equal(stats[9], 7);
step(0,8);
assert.equal(stats[10],384,'play continues after the last guard falls');
game.restart();
step(68,10);
compare('rear');
game.restart();
// Match injuryTests in tests/renderer_tests.cpp. The first reversal
// puts the original shot behind the runner. The next returns to the rail.
step(128,52);
assert.equal(stats[1],2);
step(20,1);
step(0,11);
compare('threat');
step(20,1);
step(0,11);
step(128,84);
assert.equal(stats[1],1);
compare('critical');
step(8,1);
assert.equal(game.readCover() & 3,1);
step(0,147);
assert.equal(stats[1],3);
compare('recovered');
game.restart();
step(128|256,280);
assert.equal(stats[1],1);
assert.equal(stats[9],0);
game.restart();
step(104,1);
step(96,1);
step(104,1);
step(96,32);
compare('approach');
step(96,3);
step(18,1);
step(0,3);
compare('turn');
game.restart();
for (const back of [false,true]) {
  const sequence=[];
  let last=game.readBearing();
  let held=false;
  for (let i=0;i<280;i++) {
    const down = game.readCover() & 32;
    const vault = stats[34] && (stats[37]<stats[36])===back;
    held = !held && (down ? game.readCoverPose()%12!==11 : vault);
    const first = back ? 33 : 38;
    const second = back ? 107 : 112;
    const turning = i>=first && i<first+8 || i>=second && i<second+8;
    const command = i===first ? 18 : i===second ? 17 : 0;
    step(256|(turning ? command : down && held ? 8 : 96|(held ? 8 : 0)),1);
    const hint=game.readTurn();
    if (!back && i===first-1) assert.equal(hint,1);
    if (!back && i===second-1) assert.equal(hint,3);
    assert.ok(hint===0 || hint===2 ||
      !back && hint===1 && game.readBearing()===0 && game.readRoom()===0 ||
      !back && hint===3 && game.readBearing()===1 && game.readRoom()===1);
    if (game.readBearing()!==last) sequence.push(last=game.readBearing());
  }
  assert.deepEqual(sequence,back ? [3,2] : [1,0]);
  if (!back) {
    assert.equal(game.readRoom(),2);
    compare('stockroom');
    step(20,1);
    step(0,5);
    compare('broadside');
    step(0,6);
    assert.equal(game.readBearing(),2);
    compare('reverse');
    step(0,1);
  }
}
assert.equal(game.readRoom(),0);
assert.ok(stats[1]>=1);
console.log('Matched native world frames, both directions through the shop and a full-health clear');

game.restart();
assert.equal(game.readWeapon(),1);
game.switchWeapon(-1);
step(136,12);
assert.equal(game.readWeapon(),0);
assert.equal(stats[2]+stats[9]+stats[29],0);
game.switchWeapon(-1);
assert.equal(game.readWeapon(),4);
game.switchWeapon(-1);
assert.equal(game.readWeapon(),3);
step(128,8);
step(136,1);
step(128,5);
step(144,1);
assert.equal(stats[4],60);
const paused=stats[10];
game.switchWeapon(-1);
assert.equal(game.readWeapon(),2);
assert.equal(stats[2],30);
game.switchWeapon(1);
assert.equal(stats[2],4);
assert.equal(stats[4],0);
assert.equal(stats[10],paused);
console.log('Matched paused swaps, cancelled reload and unarmed inputs');

if (process.argv.includes('--study')) {
  const size = 240 * 160 * 4;
  for (const [mode, flag] of [['steady', 0], ['handheld', 256]]) {
    game.restart();
    const frames = read('study/' + mode + '.rgba');
    const rows = read('study/' + mode + '.csv').toString().trim().split('\n').slice(1);
    assert.equal(rows.length, 376);
    assert.equal(frames.length, size * rows.length);
    for (const [i, row] of rows.entries()) {
      game.advance(Number(row.split(',')[1]) | flag);
      const start = game.paint();
      const actual = Buffer.from(game.memory.buffer, start, size);
      assert(actual.equals(frames.subarray(i * size, (i + 1) * size)), mode + ' tic ' + (i + 1));
    }
    console.log(mode, 'matched all 376 native views');
  }
}

// Crossing the DVD threshold swaps the active actor slots. Check the
// entire roster and delivery state even after leaving the market.
const pad = {'-':0, Left:1, Right:2, Down:4, A:8, B:16, Up:32, L:64, R:128};
for (const [route,zones,delivery] of [
  ['geometry/retrace',[0,1,2,3,4,5,6,5,4,3,2,1],false],
  ['district/passage',[0,1,2,3,4,5,6,7,8,9,10,11,12,11,10,9,8,7,6],true],
  ['wayfinding/avenue',[0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15],true],
  ['wayfinding/lean',[0,1,2,3,4,5,6,7,8,9,10,11,12,13,12,13],true],
  ['district/counter',[0,1,2,3,4,5,6,7,8,7,6,7],false]
]) {
  const trip = JSON.parse(readFileSync(new URL('../../trials/'+route+'.json',import.meta.url)));
  for (const cam of [0,256]) {
    game.restart();
    const visited = [0], hints = new Set();
    let reached = false, kills = 0;
    for (const [buttons,n] of trip.slice(1)) {
      const keys = buttons.split('+').reduce((k,b)=>k|pad[b],cam);
      for (let i=0;i<n;i++) {
        game.advance(keys);
        game.paint();
        const r=game.readRoute(), zone=r&15;
        if (visited.at(-1)!==zone) visited.push(zone);
        hints.add((r>>4)&3);
        if (reached) assert.ok(r&64);
        if (!reached && (r&64)) {
          assert.equal(zone,12);
          reached=true;
        }
        const roster=game.readRoster();
        assert.equal(roster>>8,11);
        assert.ok((roster&255)>=kills);
        kills=roster&255;
        assert.equal(stats[11]+stats[12]+stats[13],0);
      }
    }
    assert.deepEqual(visited,zones);
    assert.equal(reached,delivery);
    assert.equal(kills,route==='district/counter'||route==='wayfinding/lean' ? 1 : 0);
    assert.equal(!!(game.readRoute()&128),route==='wayfinding/avenue');
    assert.ok(hints.has(1) && hints.has(2));
    game.restart();
    assert.equal(game.readRoute(),0);
    assert.equal(game.readRoster(),11<<8);
  }
  console.log(route,'matched both cameras with all eleven guards accounted for');
}

// Exercise the public team controls on the same embedded binary as the solo routes.
for (const mode of [1, 2]) {
  game.restartTeam(mode);
  assert.equal(game.readTeam() & 15, 1 | (3 << 2));
  game.switchFocus();
  game.advance(0);
  game.paint();
  assert.equal(game.readTeam() & 3, 3);
  game.switchFocus();
  game.advance(0);
  assert.equal(game.readTeam() & 3, 1);
  game.restart();
  assert.equal(game.readTeam(), 0);
  compare('spawn');
}

// With identical input streams, camera choice must leave both bodies in
// exactly the same place. Compare both final views including the partner.
function pair(viewKane, moveKane) {
  game.restartTeam(2);
  for (let i = 0; i < 10; ++i) {
    game.advancePair(1, moveKane ? 2 : 0, viewKane);
    game.paint();
    assert.equal(game.readTeam() & 3, viewKane ? 3 : 1);
  }
  // Start both comparisons from a focus change, so camera smoothing has
  // the same starting point regardless of who was visible during movement.
  game.advancePair(0, 0, true);
  return [false, true].map(camera => {
    game.advancePair(0, 0, camera);
    const start = game.paint();
    return Buffer.from(new Uint8Array(game.memory.buffer, start, 240 * 160 * 4));
  });
}
const fromLynch = pair(false, true);
const fromKane = pair(true, true);
assert.ok(fromLynch.every((frame, i) => frame.equals(fromKane[i])));
assert.ok(!fromKane[1].equals(pair(true, false)[1]));
console.log('Team controls, solo reset and independent commands matched');
