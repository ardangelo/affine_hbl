local frame, last, page = 0, 0, nil
local route = nil
local function step(keys)
    emu:setKeys(keys)
    emu:runFrame()
    frame = frame + 1
    assert(frame < 2400, "replay timeout")
    local id = emu:read16(sample+24)
    local index = emu:read8(display)
    if id == 0 then return end
    assert(emu:read16(0x04000000)==0x1541, "not Mode 1")
    assert(emu:read16(0x04000008)==0x1301+index*260, "wrong hardware page")
    if id == last then
        assert(index==page, "page changed without publication")
        return
    end
    assert(id==last+1 and index~=page, "missed flip")
    last,page = id,index
    local peak,count = objects()
    if not route then return end
    assert(emu:read16(sprites+6)==0, "dropped actor")
    local tick = emu:read16(sample+26)
    local sector = emu:read16(diag+2)
    local line = string.format("PROFILE|%s|%d|%d|%d|%d|%d|%d|%d|%d",
        route,frame,index,id,tick,sector,travel(),peak,count)
    for i=0,11 do line=line.."|"..emu:read16(sample+i*2) end
    print(line)
    emu:screenshot(out.."/"..id..".png")
end
local function hold(keys,n)
    for i=1,n do step(keys) end
end
hold(0,64)
emu:screenshot(out.."/ready.png")
hold(8,6)
if compare then while ticks()<10 do step(0) end end
route = "walk"
while ticks()<196 do step(576) end
assert(phase()==3 and emu:read16(diag+2)==2, "outbound")
while ticks()<202 do step(130) end
while ticks()<204 do step(0) end
while ticks()<414 do step(576) end
assert(phase()==0 and emu:read16(diag+2)==0, "return")
-- Independent stress sample. Sweep the lens laterally past a guard and
-- run into the first counter while aiming.
route = nil
hold(8,8)
hold(0,8)
route = "aim"
hold(288,32)
hold(272,64)
hold(288,32)
hold(320,100)
print("PROFILE|OK")
