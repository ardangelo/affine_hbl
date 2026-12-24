-- Symbol addresses and output directory are supplied by measure.py.
local function word(index) return emu:read32(status + index*4) end
local function ticks() return word(10) end
local function phase() return word(0) end
local function shot(name)
    if not cost then emu:screenshot(out.."/"..name..".png") end
end
-- Inspect published hardware OAM, including overlays. Charge full bounding widths
-- even at a clipped edge, using the same conservative costs as the renderer.
local widths = {8,16,32,64, 16,32,32,64, 8,8,16,32}
local heights = {8,16,32,64, 8,8,16,32, 16,32,32,64}
local function objects()
    local rows, entries, peak = {}, 0, 0
    for i=0,127 do
        local addr = 0x07000000+i*8
        local a = emu:read16(addr)
        if (a & 0x300) ~= 0x200 then
            entries = entries+1
            local k = 1 + (a>>14)*4 + (emu:read16(addr+2)>>14)
            local scale = (a & 0x300)==0x300 and 2 or 1
            local w,h = widths[k]*scale, heights[k]*scale
            local cycles = (a & 0x100)~=0 and 10+2*w or w
            for dy=0,h-1 do
                local y = (a+dy)&255
                if y<160 then
                    rows[y] = (rows[y] or 0)+cycles
                    peak = math.max(peak,rows[y])
                end
            end
        end
    end
    assert(peak<=1210, "published OBJ row over budget")
    return peak, entries
end
local frame, last, capture = 0, nil, 0
local gaitFrames = {walk=0, sprint=0, steer=0}
local route, sequence, visibleRoute = nil, 0, nil
local function step(keys)
    emu:setKeys(keys)
    emu:runFrame()
    frame = frame + 1
    assert(frame < 3600, "encounter timeout")
    local index = emu:read8(display)
    if cost and sequence ~= emu:read16(cost+4) then
        sequence = emu:read16(cost+4)
        if route then
            print("PROFILE|COST|"..route.."|"..sequence.."|"..(emu:read16(cost)*64).."|"..
                  (emu:read16(cost+2)*64))
        end
    end
    -- At a flip the screenshot contains the last fully scanned page. Delay
    -- recording by one publication so each clip includes its landing frame.
    if record and not cost and index ~= last then
        if visibleRoute=="intake" or visibleRoute=="crossing" or visibleRoute=="turbines" then
            emu:screenshot(string.format("%s/movie/%04d.png",out,capture))
            capture = capture+1
        elseif gaitFrames[visibleRoute] then
            emu:screenshot(string.format("%s/movie/%s%04d.png",out,visibleRoute,gaitFrames[visibleRoute]))
            gaitFrames[visibleRoute] = gaitFrames[visibleRoute]+1
        end
        visibleRoute = route
    end
    if route and not cost and index ~= last then
        local peak, count = objects()
        print("PROFILE|FLIP|"..route.."|"..frame.."|"..ticks().."|"..phase().."|"..
              emu:read16(sprites+14).."|"..emu:read16(sprites+26).."|"..peak.."|"..count)
    end
    if route then
        assert(emu:read16(sprites+6)==0, "actor dropped")
        assert(emu:read16(sprites+26)+64<=128, "OAM budget")
        assert(emu:read16(diag+10)==0 and emu:read16(diag+12)==0, "invalid geometry")
    end
    last = index
end
local function hold(keys,n) for _=1,n do step(keys) end end
local function untilTick(keys,n)
    while ticks()<n do step(keys) end
end

hold(0,80)
shot("ready")
hold(8,4)
hold(4,4)
hold(0,6)
shot("clean")
hold(4,4)
hold(0,4)
hold(8,4)
hold(0,8)
local paused=ticks()
hold(0,10)
assert(paused>0 and paused==ticks(), "pause")
shot("paused")
hold(8,4)
route="exposed"
untilTick(0,58)
shot("hit")
while phase()~=5 do step(0) end
route=nil
hold(0,8)
shot("down")
assert(word(1)==0, "loss")
hold(8,4)
assert(phase()==0 and word(1)==3, "retry")
route="intake"
untilTick(32,11)
shot("raise")
untilTick(32,12)
untilTick(0,18)
shot("lock")
assert(word(8)==0, "aim lock")
untilTick(0,38)
shot("warning")
untilTick(128,42)
shot("duck")
untilTick(128,56)
shot("block")
assert(word(14)>0 and word(1)==3, "blocked shot")
untilTick(0,65)
shot("watch")
untilTick(1,68)
shot("fire")
untilTick(1,70)
shot("recover")
untilTick(1,77)
assert(phase()==1, "intake")
untilTick(0,85)
shot("push")
untilTick(2,92)
shot("eject")
untilTick(2,105)
shot("reload")
assert(word(4)>0, "reload")
untilTick(0,114)
shot("seat")
untilTick(0,127)
assert(word(2)==3, "magazine")
route="crossing"
untilTick(64,133)
shot("plant")
untilTick(64,138)
shot("vault")
untilTick(64,146)
shot("land")
untilTick(64,155)
shot("walk")
untilTick(64,167)
untilTick(256,171)
shot("run")
untilTick(256,176)
shot("gate")
while phase()==2 do step(256) end
assert(ticks()==181 and word(31)==68, "mixed crossing")
assert(phase()==3, "turbines")
route="turbines"
local start=ticks()
untilTick(0,start+5)
shot("turbines")
untilTick(16,start+18)
untilTick(1,start+30)
assert(word(21)==0, "right guard")
untilTick(160,start+54)
untilTick(130,start+65)
shot("coverreload")
untilTick(130,start+92)
shot("covered")
untilTick(128,start+104)
untilTick(0,start+111)
while phase()<4 and ticks()<start+135 do step(1) end
route=nil
hold(0,8)
shot("clear")
local result = "PROFILE|END|"..phase().."|"..word(1).."|"..word(9).."|"..ticks()
assert(phase()==4 and word(1)==3 and word(9)==7, "perfect clear")

-- Retry, then keep both guards alive while traversing the full width of the post.
hold(8,4)
untilTick(32,12)
untilTick(1,24)
assert(phase()==1, "retry after clear")
route="sprint"
while phase()~=3 do step(256) end
assert(ticks()==68 and word(31)==68, "sprint crossing")
route="sweep"
start=ticks()
untilTick(16,start+18)
shot("right")
for i=1,4 do
    local base=start+18+(i-1)*72
    untilTick(32+128,base+36)
    untilTick(16,base+72)
end
assert(word(21)==2 and word(25)==3 and phase()==3, "two live guards")
route=nil
while phase()~=5 do step(0) end
hold(8,4)
untilTick(32,12)
untilTick(1,24)
route="walk"
while phase()~=3 do step(64) end
assert(ticks()==92 and word(31)==68, "walk crossing")
route=nil
while phase()~=5 do step(0) end
hold(8,4)
untilTick(32,12)
untilTick(1,24)
route="steer"
-- A tap commits the vault. Stop, walk right, then sprint into the right lane.
untilTick(64,26)
untilTick(0,58)
assert(word(30)==0 and word(31)==20, "stop after vault")
shot("stop")
untilTick(80,71)
assert(word(30)==2 and word(31)==33, "walking approach")
untilTick(256,85)
assert(word(30)==3, "running approach")
shot("approach")
while phase()==2 do step(256) end
assert(ticks()==89 and word(8)==1 and word(31)==68, "right lane lock")
untilTick(128,100)
shot("arrive")
assert(word(3)==6 and phase()==3, "cover on arrival")
route=nil
hold(128,4)
print(result)
