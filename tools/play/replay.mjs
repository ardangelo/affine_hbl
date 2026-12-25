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
step(0,44);
compare('blocked');
step(128,4);
compare('raise');
step(128,4);
compare('aligned');
step(136,1);
compare('fire');
step(136,10);
step(8,4);
step(144,10);
compare('reload');
step(2,25);
step(0,2);
step(8,10);
compare('vault');
step(0,10);
step(32,4);
compare('walk');
step(96,8);
compare('run');
step(96,13);
compare('portal');
step(96,12);
step(0,14);
compare('second');
step(128,8);
step(136,11);
step(1,24);
step(16,40);
step(128,8);
step(136,21);
const stats = new Int32Array(game.memory.buffer, game.readStatus(), 36);
assert.equal(stats[0], 4);
assert.equal(stats[1], 3);
assert.equal(stats[9], 7);
game.restart();
step(68,10);
compare('rear');
game.restart(1);
step(128|256,280);
step(32|64|256,125);
assert.equal(stats[0],3);
assert.equal(stats[1],3);
assert.equal(stats[9],0);
step(4|64|256,125);
assert.equal(stats[0],0);
assert.equal(stats[10],530);
for (const upper of [false, true]) {
  game.restart(1);
  if (upper) step(2|256,3);
  step(32|64|256,105);
  assert.equal(game.readRoom(),upper ? 3 : 2);
  compare(upper ? 'mezzanine' : 'stockroom');
  step(32|64|256,30);
  assert.equal(game.readRoom(),4);
  compare(upper ? 'upper-merge' : 'lower-merge');
  step(4|64|256,145);
  assert.equal(stats[0],0);
  assert.equal(stats[1],3);
}
console.log('Free Run matched both aisles and merges, then returned without combat');
console.log('Sixteen exact world frames and a full-health clear in the offline build');

if (process.argv.includes('--study')) {
  const size = 240 * 160 * 4;
  for (const [mode, flag] of [['steady', 0], ['handheld', 256]]) {
    game.restart();
    const frames = read('study/' + mode + '.rgba');
    const rows = read('study/' + mode + '.csv').toString().trim().split('\n').slice(1);
    assert.equal(rows.length, 299);
    assert.equal(frames.length, size * rows.length);
    for (const [i, row] of rows.entries()) {
      game.advance(Number(row.split(',')[1]) | flag);
      const start = game.paint();
      const actual = Buffer.from(game.memory.buffer, start, size);
      assert(actual.equals(frames.subarray(i * size, (i + 1) * size)), mode + ' tic ' + (i + 1));
    }
    console.log(mode, 'matched all 299 native views');
  }
}
