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
local gaitFrames = {walk=0, sprint=0, steer=0, sweep=0}
local route, sequence, visibleRoute = nil, 0, nil
local function coordinate(i)
    local v = emu:read32(camera[i])
    if v>=2147483648 then v = v-4294967296 end
    return v
end
local eye
local function movieFrame(name)
    local pitch = eye[4]
    assert(eye[6] or (pitch==emu:read16(diag+18) and eye[5]==emu:read16(diag+16)),
           "camera publication "..name)
    if pitch>=32768 then pitch = pitch-65536 end
    print("PROFILE|SHOT|"..name.."|"..frame.."|"..pitch.."|"..
          eye[1].."|"..eye[2].."|"..eye[3].."|"..eye[5])
    emu:screenshot(out.."/movie/"..name..".png")
end
local function step(keys)
    emu:setKeys(keys)
    emu:runFrame()
    frame = frame + 1
    assert(frame < 6000, "encounter timeout")
    local index = emu:read8(display)
    -- The next simulation can already be running when the flip is seen.
    -- Cache the camera between flips. Diagnostics can already describe
    -- the next view at the flip when a render finishes early.
    if record and not cost and index == last then
        eye = {coordinate(1),coordinate(2),coordinate(3),emu:read16(camera[4]),emu:read16(camera[5])}
        eye[6] = eye[4]==emu:read16(diag+18) and eye[5]==emu:read16(diag+16)
    end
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
            movieFrame(string.format("%04d",capture))
            capture = capture+1
        elseif gaitFrames[visibleRoute] then
            movieFrame(string.format("%s%04d",visibleRoute,gaitFrames[visibleRoute]))
            gaitFrames[visibleRoute] = gaitFrames[visibleRoute]+1
        end
        visibleRoute = route
    end
    if route and not cost and index ~= last then
        local peak, count = objects()
        print("PROFILE|FLIP|"..route.."|"..frame.."|"..ticks().."|"..phase().."|"..
              emu:read16(sprites+14).."|"..emu:read16(sprites+26).."|"..peak.."|"..count.."|"..emu:read16(sprites+12).."|"..emu:read16(sprites+24))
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
if handheld then
    hold(4,4)
    hold(0,4)
end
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
local A,B,R,L,up,down,left,right=1,2,256,512,64,128,32,16
local function retry()
    hold(8,4)
    assert(phase()==0 and word(1)==3, "retry")
end
local function die()
    route=nil
    while phase()~=5 do step(R) end
    hold(0,8)
end
route="exposed"
untilTick(down+L,30)
shot("rear")
untilTick(R,58)
shot("hit")
untilTick(R,268)
die()
shot("down")
assert(word(1)==0, "loss")

-- Same input boundaries as check.cpp and replay.mjs.
retry()
route="intake"
untilTick(left,12)
untilTick(0,56)
shot("block")
assert(word(14)>0 and word(1)==3, "automatic cover")
untilTick(R,57)
assert(word(3)==1, "muzzle obstruction")
untilTick(R,60)
shot("raise")
untilTick(R,64)
shot("lock")
assert(word(8)==0 and word(28)==8, "aim lock")
untilTick(R+A,67)
shot("fire")
untilTick(R+A,75)
untilTick(A,79)
assert(phase()==1 and word(31)==0 and word(9)==2, "no held vault")
untilTick(B+R,89)
shot("reload")
untilTick(right,114)
untilTick(0,116)
assert(word(2)==3, "magazine")
route="crossing"
untilTick(A,126)
shot("vault")
untilTick(0,136)
shot("land")
untilTick(up,140)
shot("walk")
untilTick(up+L,148)
shot("run")
untilTick(up+L,161)
shot("gate")
untilTick(up+L,173)
untilTick(0,187)
assert(phase()==3 and word(14)>0 and word(1)==3, "arrival under fire")
shot("arrive")
route="turbines"
untilTick(R,195)
assert(word(8)==1, "right guard")
untilTick(R+A,206)
assert(word(21)==0, "right guard down")
untilTick(left,230)
untilTick(B,270)
shot("covered")
untilTick(R,278)
untilTick(R+A,299)
route=nil
hold(0,8)
shot("clear")
local result = "PROFILE|END|"..phase().."|"..word(1).."|"..word(9).."|"..ticks()
assert(phase()==4 and word(1)==3 and word(9)==7, "perfect clear")

local function setup()
    retry()
    untilTick(left,12)
    untilTick(R+A,26)
    assert(phase()==1, "retry after clear")
    untilTick(0,34)
end
setup()
route="sprint"
untilTick(A,54)
untilTick(up+L,90)
assert(phase()==3 and word(33)==1, "sprinting to cover")
route="sweep"
for i=1,3 do
    local base=90+(i-1)*96
    untilTick(right,base+48)
    untilTick(left,base+96)
end
assert(word(21)==2 and word(25)==3 and phase()==3, "two live guards")
die()
setup()
route="walk"
untilTick(A,54)
untilTick(up,116)
assert(phase()==3 and word(33)==1 and word(1)==2, "damage during walk")
die()
setup()
route="steer"
untilTick(A,35)
untilTick(0,62)
assert(word(30)==0 and word(31)==0, "stop after vault")
shot("stop")
untilTick(up+right,91)
untilTick(up+L,116)
assert(word(33)==1, "diagonal approach")
untilTick(R,124)
shot("right")
untilTick(down+R,140)
untilTick(down,156)
route=nil
hold(0,4)
print(result)
