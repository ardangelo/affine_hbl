-- Symbol addresses and output directory are supplied by shop_replay.py.
local function word(index) return emu:read32(status + index*4) end
local function ticks() return word(10) end
local function phase() return word(0) end
local function travel() return emu:read16(diag+20) end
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
local frame, last, route, sequence = 0, nil, nil, 0
local colors = {}
local function step(keys)
    emu:setKeys(keys)
    emu:runFrame()
    frame = frame + 1
    assert(frame < 7000, "encounter timeout")
    local index = emu:read8(display)
    if cost and sequence ~= emu:read16(cost+2) then
        sequence = emu:read16(cost+2)
        if route then
            print("PROFILE|COST|"..route.."|"..sequence.."|"..(emu:read16(cost)*64).."|"..travel())
        end
    end
    if route and index ~= last then colors[emu:read16(0x05000000+127*2)] = true end
    if route and not cost and index ~= last then
        local peak, count = objects()
        print("PROFILE|FLIP|"..route.."|"..frame.."|"..ticks().."|"..phase().."|"..
              emu:read16(sprites+14).."|"..emu:read16(sprites+26).."|"..peak.."|"..count.."|"..emu:read16(sprites+12).."|"..emu:read16(sprites+24).."|"..travel())
    end
    if route then
        assert(emu:read16(sprites+6)==0, "actor dropped "..route.." tic "..ticks())
        assert(emu:read16(sprites+26)+64<=128, "OAM budget")
        assert(emu:read16(diag+10)==0 and emu:read16(diag+12)==0, "invalid geometry")
    end
    last = index
end
local function hold(keys,n) for _=1,n do step(keys) end end
local function untilTick(keys,n)
    while ticks()<n do step(keys) end
end

local function startCombat()
    hold(256+8,2) -- R + Start
    hold(0,2)
end
hold(0,80)
if fork then
    for _,arm in ipairs({"lower","upper"}) do
        hold(8,4)
        route=arm
        hold(arm=="upper" and 16 or 0,6)
        for _,key in ipairs({576,640}) do
            local crossed, merged = false, false
            for i=1,190 do
                step(key)
                local z = travel()
                local sector = emu:read16(diag+2)
                if z>=4608 and z<5120 then
                    assert(sector==(arm=="lower" and 2 or 1), "wrong fork on "..arm)
                    if not crossed and key==576 then shot(arm) end
                    crossed = true
                elseif z>=8512 and z<8832 then
                    assert(sector==3, "missing common bend")
                    if not merged and key==576 then shot(arm.."-merge") end
                    merged = true
                end
            end
            assert(crossed and merged and travel()==0, "incomplete "..arm)
        end
        assert(emu:read16(diag+2)==0 and word(1)==3, "failed return")
        route=nil
    end
    print("PROFILE|FORK")
    return
end
if chain then
    -- Disposable three-room fixture. Clear the lookout, recenter, then
    -- sprint across both gates and return through the same two bends.
    route="chain"
    startCombat()
    hold(32,24)
    hold(257,30)
    hold(16,24)
    hold(576,139)
    assert(emu:read16(diag+2)==2 and travel()==0, "missed last room")
    shot("exit")
    hold(640,140)
    assert(emu:read16(diag+2)==0 and travel()==0, "missed return")
    print("PROFILE|CHAIN")
    return
end
if not handheld then
    hold(2,4)
    hold(0,4)
end
shot("ready")
-- Default start. Wait exposed, then pass every live guard in both directions.
hold(8,4)
route="free"
untilTick(256,280)
assert(word(1)==3 and word(6)==0 and word(9)==0, "free run damage")
-- Both aisles are visible from the Gallery. Check which one the eye
-- actually entered, including when backing out of Returns.
local function aisle(key, target, room, name)
    local crossed = false
    while ticks()<target do
        step(key)
        local sector = emu:read16(diag+2)
        if sector==2 or sector==3 then
            assert(sector==room, "wrong aisle on "..route)
            if not crossed and key==576 then shot(name) end
            crossed = true
        end
    end
    assert(crossed and travel()==0, "missed aisle on "..route)
    assert(emu:read16(diag+2)==(key==576 and 4 or 0), "missed destination")
end
aisle(576,440,2,"stockroom")
assert(phase()==3 and word(33)==0, "free run blocked")
shot("free-run")
aisle(640,604,2)
assert(phase()==0 and word(17)==2 and word(21)==2 and word(25)==3, "free run return")
route=nil
hold(8,4)
route="upper"
untilTick(16,5)
aisle(576,165,3,"mezzanine")
shot("returns")
aisle(640,329,3)
assert(phase()==0 and word(1)==3 and word(9)==0, "upper return")
route=nil
hold(0,4)
startCombat()
hold(0,8)
hold(4,4)
hold(0,6)
local paused=ticks()
assert(paused>0)
shot("paused")
hold(1,4)
hold(0,4)
assert(ticks()==paused, "pause")
hold(4,4)
hold(0,8)
shot("clean")
startCombat()
hold(0,4)
assert(ticks()<paused+5 and word(1)==3,"reset")
local A,B,R,L,up,down,left,right=1,2,256,512,64,128,32,16
local function retry()
    startCombat()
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

-- Same input boundaries as renderer_tests.cpp and replay.mjs.
retry()
route="arcade"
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
untilTick(up+L,156)
shot("entry")
untilTick(up+L,159)
shot("pan")
untilTick(up+L,161)
shot("gate")
untilTick(up+L,164)
shot("turn")
assert(travel()>0, "no turn during sprint")
untilTick(up+L,167)
shot("bend")
untilTick(up+L,170)
shot("exit")
untilTick(up+L,173)
untilTick(0,187)
assert(phase()==3 and word(14)>0 and word(1)==3, "arrival under fire")
shot("arrive")
route="gallery"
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
-- Engage a guard before leaving the curve. Reload after the first fight.
setup()
route="turnfight"
untilTick(right+B,59)
untilTick(0,70)
untilTick(A,90)
untilTick(up,94)
untilTick(up+L,123)
untilTick(R,133)
assert(travel()>0 and word(8)==1, "turn target")
shot("turn-lock")
untilTick(R+A,145)
assert(travel()>0 and word(21)==0, "turn kill")
shot("turn-kill")
route=nil
hold(0,4)
-- Stop inside the bend, pan and aim without advancing, then back out.
setup()
untilTick(A,54)
route="reverse"
untilTick(up+L,79)
untilTick(0,82)
local mid = travel()
assert(mid>0,"missed bend")
shot("hold")
untilTick(left,88)
untilTick(R,99)
assert(travel()==mid, "aim advanced the curve")
shot("aim-turn")
untilTick(right+R,109)
untilTick(0,116)
assert(travel()==mid, "strafe advanced the curve")
shot("strafe-turn")
untilTick(down,135)
assert(travel()==0, "reverse exit")
untilTick(up,155)
assert(travel()>0, "forward reentry")
untilTick(up,176)
assert(travel()==0, "forward exit")
untilTick(down,191)
assert(travel()>0, "backward reentry")
untilTick(0,210)
route=nil
hold(4,4)
hold(0,8)
local stopped = travel()
hold(up,8)
assert(stopped>0 and stopped==travel(), "paused turn")
startCombat()
hold(0,6)
assert(travel()==0 and word(1)==3, "reset during turn")
assert(colors[6253] and colors[12479] and colors[28607], "neon colors")
print(result)
