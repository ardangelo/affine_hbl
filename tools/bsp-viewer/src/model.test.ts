import {describe,expect,test} from "bun:test";
import doorway from "../../../game/generated/doorway.json";
import {decodeCanonical,initialCamera,resolveProvenance,traceRow,worldToThree,ViewerState} from "./model";

describe("canonical BSP viewer model",()=>{
  const map=decodeCanonical(doorway);
  test("decodes generated arrays without requantization",()=>{
    expect(map.schema).toBe(2);expect(map.layer_stacks).toEqual([0,1,1,0]);
    expect(worldToThree({y:-256,z:512},3)).toEqual([3,-1,2]);
  });
  test("resolves canonical and source picking IDs",()=>{
    const picked=resolveProvenance(map,"linedef",2);
    expect(picked.Source).toBe("door-a-b");expect(picked.Canonical).toBe(2);
  });
  test("camera and row trace follow authored stacks",()=>{
    const camera=initialCamera(map);expect(camera.z).toBe(4);expect(camera.fov).toBeCloseTo(60,2);
    const state:ViewerState={tab:"engine",camera:{...camera,z:20},showNodes:true,showSegs:true,showFrustum:true,scanline:80};
    expect(traceRow(map,state).stack).toBe("layer-b → layer-a");
  });
  test("invalid canonical references fail loudly",()=>{
    const bad=structuredClone(doorway);bad.linedefs[0]!.v0=9999;
    expect(()=>decodeCanonical(bad)).toThrow("invalid vertex");
  });
  test("rejects invalid structural BSP references",()=>{
    const badChild=structuredClone(doorway);badChild.nodes[0]!.front=9999;
    expect(()=>decodeCanonical(badChild)).toThrow("invalid child");
    const badRoot=structuredClone(doorway);badRoot.root=9999;
    expect(()=>decodeCanonical(badRoot)).toThrow("invalid BSP root");
  });
});
