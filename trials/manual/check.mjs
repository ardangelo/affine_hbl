// Exercise the exact Wasm binary packaged for offline play.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
const html=readFileSync('build/shop/LastCopy.html','utf8');
const data=html.match(/atob\('([^']+)'\)/)[1];
const {instance}=await WebAssembly.instantiate(Buffer.from(data,'base64'));
const g=instance.exports;
g._initialize();
const pad={A:8,B:16,Left:1,Right:2,Up:32,Down:4,R:128,L:64,'-':0};
for (const name of ['doors','return','shot','passage','turnwalk']) {
    for (const camera of [0,256]) {
        const route=JSON.parse(readFileSync('trials/manual/'+name+'.json','utf8'));
        g.restart();
        const status=new Int32Array(g.memory.buffer,g.readStatus(),36);
        let turns=0,bearing=0,t=0;
        for (const [buttons,duration] of route.slice(1)) {
            const keys=buttons.split('+').reduce((m,k)=>m|pad[k],camera);
            for(let i=0;i<duration;i++) {
                g.advance(keys);
                g.paint();
                ++t;
                assert.equal(status[11]+status[12]+status[13],0);
                if(g.readBearing()!==bearing) ++turns;
                bearing=g.readBearing();
                if(name==='shot' && t===55) assert.equal(status[17],1);
                if(name==='shot' && t===91) assert.deepEqual([status[1],status[2],status[4]],[2,2,0]);
            }
        }
        assert.equal(turns, name==='turnwalk' ? 62 : name==='return' ? 5 : 2);
        if(name==='passage' || name==='turnwalk') assert.ok(g.readRoute()&64);
        if(name==='shot') assert.equal(status[2],3);
        if(name==='return') assert.equal(g.readRoom(),0);
        if(name==='doors') assert.equal(g.readRoom(),2);
    }
    console.log(name,'passed on both browser cameras');
}
