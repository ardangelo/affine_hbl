export type Vertex={y:number;z:number};
export type Layer={id:string;x_offset:number;x_width:number;texels_per_unit:number};
export type Sector={id:string;polygon_offset:number;polygon_count:number;stack_offset:number;stack_count:number;light_level:number};
export type Linedef={id:string;v0:number;v1:number;front_sector:number;back_sector:number;sidedef_offset:number;sidedef_count:number};
export type Sidedef={id:string;linedef:number;side:number;layer:number;material:number;texture_v0:number;texture_v1:number};
export type CanonicalMap={schema:number;name:string;asset_hash:string;vertices:Vertex[];layers:Layer[];sectors:Sector[];linedefs:Linedef[];sidedefs:Sidedef[];render_surfaces:{layer:number;side:number;lighting_group:number;x_left_q8:number;x_right_q8:number;texels_per_unit_q8:number;material_u0:number;material_v0:number;material_v1:number;texture_v0_q8:number;texture_v_delta_q8:number}[];segs:{v0:number;v1:number;linedef:number;authored_order:number}[];nodes:{y:number;z:number;dy:number;dz:number;seg_offset:number;seg_count:number;front:number;back:number}[];sector_polygon_vertices:number[];layer_stacks:number[];spawns:{x:number;y:number;z:number;pitch:number;fov:number;sector:number}[];probes:unknown[];root:number;analysis:Record<string,number|boolean>};
export type Camera={x:number;y:number;z:number;pitch:number;fov:number};
export type ViewerState={tab:"structural"|"engine";camera:Camera;showNodes:boolean;showSegs:boolean;showFrustum:boolean;selected?:{kind:string;index:number};scanline:number};
export function decodeCanonical(input:unknown):CanonicalMap{if(!input||typeof input!=="object")throw new Error("canonical payload is not an object");const map=input as Partial<CanonicalMap>;if(map.schema!==3||!Array.isArray(map.vertices)||!Array.isArray(map.linedefs)||!Array.isArray(map.sidedefs)||!Array.isArray(map.render_surfaces)||map.render_surfaces.length!==map.sidedefs.length||!Array.isArray(map.sectors)||!Array.isArray(map.layers)||!Array.isArray(map.segs)||!Array.isArray(map.nodes))throw new Error("unsupported canonical BSP schema");if(map.sectors.some(sector=>!Number.isInteger(sector.light_level)||sector.light_level<0||sector.light_level>31)||map.render_surfaces.some(surface=>!Number.isInteger(surface.lighting_group)||surface.lighting_group<0||surface.lighting_group>1))throw new Error("invalid canonical lighting fields");for(const line of map.linedefs)if(line.v0>=map.vertices.length||line.v1>=map.vertices.length)throw new Error(`linedef ${line.id} has invalid vertex`);if(typeof map.root!=="number"||(map.nodes.length===0?map.root!==65535:map.root>=map.nodes.length))throw new Error("invalid BSP root");for(const [index,node] of map.nodes.entries()){if(node.seg_offset+node.seg_count>map.segs.length)throw new Error(`node ${index} has invalid segment range`);if((node.front!==65535&&node.front>=map.nodes.length)||(node.back!==65535&&node.back>=map.nodes.length))throw new Error(`node ${index} has invalid child`)}return map as CanonicalMap}
export function q8(raw:number):number{return raw/256}
export function worldToThree(vertex:Vertex,x=0):[number,number,number]{return[x,q8(vertex.y),q8(vertex.z)]}
export function initialCamera(map:CanonicalMap):Camera{const spawn=map.spawns[0];if(!spawn)throw new Error("canonical map has no spawn");return{x:q8(spawn.x),y:q8(spawn.y),z:q8(spawn.z),pitch:spawn.pitch*360/65536,fov:spawn.fov*360/65536}}
export function resolveProvenance(map:CanonicalMap,kind:string,index:number):Record<string,string|number>{if(kind==="linedef"){const line=map.linedefs[index];if(!line)throw new Error("invalid linedef selection");return{Kind:"Linedef",Canonical:index,Source:line.id,Front:line.front_sector,Back:line.back_sector===65535?"exterior":line.back_sector}}if(kind==="sector"){const sector=map.sectors[index];if(!sector)throw new Error("invalid sector selection");return{Kind:"Sector",Canonical:index,Source:sector.id,"Stack entries":sector.stack_count,"Light level":sector.light_level}}if(kind==="layer"){const layer=map.layers[index];if(!layer)throw new Error("invalid layer selection");return{Kind:"Layer",Canonical:index,Source:layer.id,"X offset":q8(layer.x_offset),"X width":q8(layer.x_width)}}return{Kind:kind,Canonical:index}}
function contains(sector:Sector,map:CanonicalMap,y:number,z:number):boolean{
 const ids=map.sector_polygon_vertices.slice(sector.polygon_offset,sector.polygon_offset+sector.polygon_count);let inside=false;
 for(let i=0,j=ids.length-1;i<ids.length;j=i++){
  const a=map.vertices[ids[i]!]!,b=map.vertices[ids[j]!]!,ay=q8(a.y),az=q8(a.z),by=q8(b.y),bz=q8(b.z);
  const cross=(z-az)*(by-ay)-(y-ay)*(bz-az);
  if(Math.abs(cross)<1e-9&&y>=Math.min(ay,by)&&y<=Math.max(ay,by)&&z>=Math.min(az,bz)&&z<=Math.max(az,bz))return true;
  if((az>z)!==(bz>z)&&y<ay+(by-ay)*(z-az)/(bz-az))inside=!inside;
 }
 return inside;
}
export function traceRow(map:CanonicalMap,state:ViewerState):Record<string,string|number>{
 const sector=map.sectors.find(candidate=>contains(candidate,map,state.camera.y,state.camera.z));
 return{row:state.scanline,sector:sector?.id??"exterior",stack:sector?map.layer_stacks.slice(sector.stack_offset,sector.stack_offset+sector.stack_count).map(i=>map.layers[i]?.id).join(" → "):"empty",pitch:state.camera.pitch,fov:state.camera.fov};
}
