// Check the actual binary embedded in the offline page against the native render probe.
import { readFileSync } from 'node:fs';
import assert from 'node:assert/strict';
const dir = new URL('../../build/sump07/', import.meta.url);
const read = file => readFileSync(new URL(file, dir));
const base64 = read('Sump07.html').toString().match(/atob\('([^']+)'\)/)[1];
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
  const composed = game.paintPlayer();
  assert(Buffer.from(game.memory.buffer, composed, 240*160*4).equals(read(name + '-player.rgba')), name);
}
compare('spawn');
step(1, 12);
compare('aligned');
step(4, 40);
compare('blocked');
step(0, 6);
compare('reload');
step(8, 11);
step(16, 40);
step(32, 10);
compare('vault');
step(32, 46);
compare('portal');
step(32, 12);
compare('second');
step(2, 13);
step(8, 11);
step(5, 24);
step(20, 42);
step(4, 12);
step(0, 6);
step(8, 21);
const stats = new Int32Array(game.memory.buffer, game.readStatus(), 27);
assert.equal(stats[0], 4);
assert.equal(stats[1], 3);
assert.equal(stats[9], 7);
game.restart();
step(1,12);
step(8,11);
step(32,1);
step(0,29);
step(34,13);
step(72,3);
compare('run');
console.log('Eight exact scene and player frame pairs and a full-health clear in the offline build');
