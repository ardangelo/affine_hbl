// Replay the release inputs on the production Wasm bundle.
import {readFileSync} from 'node:fs';
import assert from 'node:assert/strict';

const html = readFileSync('build/shop/LastCopy.html','utf8');
const encoded = html.match(/atob\('([^']+)'\)/)[1];
const {instance} = await WebAssembly.instantiate(Buffer.from(encoded, 'base64'));
const game = instance.exports;
game._initialize();
const buttons = {'-':0, Left:1, Right:2, Down:4, A:8, B:16, Up:32, L:64, R:128};

for (const name of ['marquee/approach','marquee/side','marquee/alcove','marquee/exitturn','marquee/stairwalk','marquee/clear','marquee/flank','marquee/cover','marquee/direct','marquee/retreat','marquee/hall','marquee/cross','marquee/hallback','marquee/glass','marquee/early','marquee/late','marquee/shopback','marquee/ai',
    'enemies/impact','enemies/bodies','enemies/pursuit','enemies/wound','enemies/suppress','enemies/pass','enemies/passai','enemies/floorai',
    'enemies/counter-backout','enemies/counter-sprint','marquee/lynch']) {
    const [start, ...tape] = JSON.parse(readFileSync('trials/'+name+'.json','utf8'));
    const ai=/\/(ai|passai|floorai|counter-backout|counter-sprint|lynch)$/.test(name);
    assert.deepEqual(start,[ai?'Start':'Start+Right',1]);
    game.restartTeam(+ai);
    const state = new Int32Array(game.memory.buffer,game.readStatus(),14);
    let tic = 0;
    const visited = new Set(), contacts = new Set();
    for (const [chord,length] of tape) {
        const keys = chord.split('+').reduce((mask,key) => {
            assert(Object.hasOwn(buttons,key));
            return mask | buttons[key];
        },256);
        for (let j=0; j<length; j++) {
            game.advance(keys);
            game.paint();
            assert.equal(state[10],++tic);
            assert.equal(state[11]+state[12]+state[13],0);
            assert(state[1]>0);
            const cover = game.readCover() & 3;
            if (cover) contacts.add(cover);
            visited.add(game.readRoute() & 15);
        }
    }
    assert.equal(game.readRoster() >> 8,6);
    if (name.startsWith('enemies/')) {
        const kills = game.readRoster() & 255;
        const through = name==='enemies/pass' || name==='enemies/passai';
        assert.deepEqual([...visited], through ? [2,6,7] : [2,6]);
        const expectedKills = /\/(floorai|counter-backout|counter-sprint)$/.test(name) ? 2 : Number(/\/(bodies|pursuit|pass)$/.test(name));
        assert.equal(kills, expectedKills);
        if (name.endsWith('/impact')) assert.equal(state[1],1);
        console.log(name,tic,'tics');
        continue;
    }
    if (name.endsWith('/stairwalk') || name.endsWith('/side')) {
        assert.deepEqual([...visited], [2]);
    } else if (name.endsWith('/approach')) {
        assert.deepEqual([...visited], [2,6]);
    } else if (name.endsWith('/cover')) {
        assert.deepEqual([...contacts].sort(),[2,3]);
    } else {
        const second=/\/(alcove|hall|cross|hallback|early|late|ai|lynch|shopback)$/.test(name);
        const market=/\/(exitturn|early|late|ai|lynch|shopback)$/.test(name);
        assert.deepEqual([...visited],market?[2,6,7,8,12]:second?[2,6,7,8]:[2,6,7]);
        assert.equal(!!(game.readRoute() & 128),/\/(early|late|ai|lynch|shopback)$/.test(name));
        assert.equal(game.readRoute() & 15,name.endsWith('/retreat') ? 2 : /\/(hallback|shopback)$/.test(name) ? 6 : market ? 12 : second ? 8 : 7);
    }
    if (name.endsWith('/retreat') || name.endsWith('/clear'))
        assert.equal(game.readRoster() & 255,2);
    if (name.endsWith('/glass')) assert(contacts.size);
    if (name.endsWith('/lynch')) assert.equal(game.readRoster() & 255,5);
    else if (ai || name.endsWith('/shopback')) assert.equal(game.readRoster() & 255,6);
    if (name.includes('/hall')) assert.equal(game.readRoster() & 255,3);
    console.log(name,tic,'tics');
}
