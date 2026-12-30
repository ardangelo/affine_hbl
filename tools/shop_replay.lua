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
local frame, last, route, sequence = 0, nil, nil, 0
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
    assert(peak<=1210, "published OBJ row over budget at "..tostring(route).." tic "..ticks().." ("..peak.." cycles)")
    return peak, entries
end
local colors = {}
local function step(keys)
    emu:setKeys(keys)
    emu:runFrame()
    frame = frame + 1
    assert(frame < 8500, "encounter timeout")
    local index = emu:read8(display)
    if cost and sequence ~= emu:read16(cost+2) then
        sequence = emu:read16(cost+2)
        if route then
            if upload then
                print("PROFILE|UPLOAD|"..route.."|"..sequence.."|"..emu:read16(upload)..
                      "|"..(emu:read16(upload+2)*64).."|"..emu:read16(upload+4))
            end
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
    hold(8,2) -- Start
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
        assert(emu:read16(diag+2)==0 and word(1)>=1, "failed return")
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
    hold(257,8) hold(256,16) hold(257,6)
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
local A,B,R,L,up,down,left,right=1,2,256,512,64,128,32,16
local function retry()
    startCombat()
    assert(phase()==0 and word(1)==3 and emu:read8(attached)==0, "retry")
end
-- Tap A only when the approach is legal. Sprinting alone must stop at a rail.
local function vault()
    local start=ticks()
    untilTick(A,start+1)
    assert(word(31)==0 and emu:read8(attached)==1, "rail attachment on "..route.." tic "..start)
    untilTick(0,start+2)
    untilTick(A+up,start+3)
    assert(word(30)==1 and word(31)==2, "vault failed on "..route.." tic "..start)
    untilTick(0,start+22)
    assert(word(31)==0, "incomplete vault")
end
local function nextRail()
    local limit=ticks()+60
    while word(34)==0 and ticks()<limit do step(up+L) end
    assert(word(34)==1, "missed rail on "..route)
    vault()
end
-- Quarter-turns use one B chord and plant the feet for eight tics.
local function corner(direction,name)
    local start=ticks()
    local before=emu:read32(bearing)
    untilTick(B+direction,start+1)
    untilTick(0,start+5)
    assert(travel()>0 and word(30)==0, "missing planted turn on "..route.." tic "..start)
    if name then shot(name) end
    untilTick(0,start+8)
    local delta=direction==right and 1 or 3
    assert(emu:read32(bearing)==((before+delta)%4), "wrong bearing on "..route)
end
local function sprint(n) untilTick(up+L,ticks()+n) end
-- The first aim after boot has a different player tile upload history.
-- Exercise both starts with identical combat inputs.
if direct then
    hold(8,2)
else
    shot("ready")
    -- Wait exposed, then pass every live guard in both directions.
    hold(8,4)
    route="pursuit"
    untilTick(256,58)
    assert(word(1)==2 and word(6)>0 and word(9)==0, "exposed hit")
    vault()
    untilTick(576,85)
    shot("side")
    sprint(11)
    corner(right,"right-out")
    nextRail()
    sprint(25)
    corner(left,"left-out")
    untilTick(576,260)
    assert(phase()==3 and emu:read16(diag+2)==2, "missed stockroom")
    shot("stockroom")
    untilTick(130,265)
    untilTick(0,267)
    shot("broadside")
    untilTick(576,273)
    shot("about-face")
    sprint(32)
    corner(right,"right-home")
    nextRail()
    sprint(19)
    corner(left,"left-home")
    nextRail()
    untilTick(576,514)
    assert(phase()==0 and emu:read16(diag+2)==0 and word(17)==2 and word(21)==2 and word(25)==3, "pursuit return")
    route=nil
    hold(0,4)
    -- Sprint into the arch from the two sides of the entrance.
    for _,lane in ipairs({"west","east"}) do
        hold(8,4)
        route=lane
        untilTick(lane=="west" and 32 or 16,19)
        vault()
        sprint(16)
        corner(right)
        nextRail()
        sprint(25)
        corner(left)
        untilTick(576,184)
        assert(phase()==3 and emu:read16(diag+2)==2, "blocked "..lane)
        route=nil
        hold(0,4)
    end
    -- Enter the right jamb. A direction alone cannot cross the opening.
    hold(8,4)
    route="cover"
    vault()
    sprint(16)
    corner(right)
    sprint(9)
    untilTick(right,63)
    untilTick(A,64)
    untilTick(0,72)
    shot("jamb")
    assert(emu:read8(attached)==3 and emu:read8(crossing)==0, "right jamb")
    untilTick(left,78)
    assert(emu:read8(attached)==3 and emu:read8(crossing)==0, "uncommanded transfer")
    untilTick(left+A,79)
    assert(emu:read8(crossing)==1, "missing transfer")
    untilTick(0,98)
    assert(emu:read8(attached)==2 and emu:read8(crossing)==0, "left jamb")
    shot("hidden")
    untilTick(A,99)
    untilTick(0,113)
    assert(word(9)==1, "blind fire")
    untilTick(down,115)
    untilTick(right,127)
    assert(emu:read8(attached)==0, "leave cover")
    nextRail()
    untilTick(up+L,166)
    untilTick(right,206)
    untilTick(0,214)
    shot("display")
    untilTick(left,250)
    assert(phase()==3 and emu:read16(diag+2)==1, "missed cover strafe")
    route=nil
    hold(0,4)
    -- Reproduce the old stuck lane, 2.5 units left after the Gallery vault.
    hold(8,4)
    route="offset"
    vault()
    sprint(16)
    corner(right)
    nextRail()
    sprint(3)
    untilTick(0,ticks()+12)
    untilTick(left,ticks()+10)
    sprint(22)
    corner(left,"offset-left")
    untilTick(576,178)
    assert(phase()==3 and emu:read16(diag+2)==2, "blocked off-center approach")
    route=nil
    hold(0,4)
    startCombat()
    hold(0,8)
    hold(6,4)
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
    route="exposed"
    untilTick(down+L,30)
    shot("rear")
    untilTick(R,58)
    shot("hit")
    untilTick(R,268)
    assert(word(1)==1 and word(6)==10 and emu:read8(fallen)==1, "third shot at health floor")
    untilTick(R,280)
    shot("survive")
    assert(word(1)==1 and word(6)==0, "health floor")
    untilTick(right,288)
    shot("crawl")
    untilTick(A,289)
    untilTick(0,297)
    untilTick(left,301)
    assert(word(30)==2 and word(1)==1 and emu:read8(fallen)==0, "stand after knockdown")
    route=nil

    retry()
end
-- Same input boundaries as renderer_tests.cpp and replay.mjs.
route="arcade"
untilTick(left,12)
untilTick(A,13)
untilTick(0,56)
shot("block")
assert(word(14)>0 and word(1)==3 and emu:read8(attached)==1, "initial cover")
untilTick(R,57)
assert(word(35)==5 and word(9)==0, "initial rise")
untilTick(R,60)
shot("raise")
untilTick(R,64)
shot("lock")
assert(word(8)==0 and word(28)==8, "aim lock")
untilTick(R+A,65)
untilTick(R,67)
shot("fire")
untilTick(R,74)
untilTick(R+A,75)
untilTick(A,79)
assert(phase()==1 and word(31)==0 and word(9)==2, "no held vault")
untilTick(B+R,80)
untilTick(R,89)
shot("reload")
untilTick(right,129)
untilTick(0,131)
assert(word(2)==15, "magazine")
route="crossing"
untilTick(A+up,141)
shot("vault")
untilTick(0,151)
shot("land")
untilTick(up,155)
shot("walk")
untilTick(up+L,161)
shot("entry")
untilTick(up+L,169)
corner(right,"turn")
assert(phase()==1, "unsafe turn")
untilTick(up+L,183)
untilTick(0,190)
shot("gate")
untilTick(up+L,202)
untilTick(right,215)
untilTick(A,216)
untilTick(0,252)
assert(phase()==3 and word(14)>0 and word(1)==3, "arrival under fire")
shot("arrive")
route="gallery"
untilTick(R,260)
assert(word(8)==1, "right guard")
untilTick(R+A,261)
untilTick(R,270)
untilTick(R+A,271)
assert(word(21)==0, "right guard down")
untilTick(left,295)
untilTick(B+R,296)
untilTick(0,347)
assert(word(2)==15,"second magazine")
shot("covered")
untilTick(R,355)
untilTick(R+A,356)
untilTick(R,365)
untilTick(R+A,366)
untilTick(R,375)
untilTick(R+A,376)
local result = "PROFILE|END|"..phase().."|"..word(1).."|"..word(9).."|"..ticks()
assert(phase()==4 and word(1)==3 and word(9)==7, "perfect clear")

untilTick(0,380)
shot("clear")
untilTick(right,384)
assert(word(30)==2 and word(17)==0 and word(21)==0 and word(25)==0, "movement after clear")
route=nil
if direct then print(result) return end

local function setup()
    hold(8,2) -- Start, then steer on the first live tic.
    untilTick(left,12)
    untilTick(R+A,16)
    untilTick(R,25)
    untilTick(R+A,26)
    assert(phase()==1, "retry after clear hp="..word(17).." shots="..word(9).." lock="..word(8).." tic="..ticks())
    untilTick(0,27)
    untilTick(A,28)
    untilTick(0,34)
end
setup()
route="sprint"
untilTick(A+up,54)
untilTick(up+L,71)
corner(right)
untilTick(up+L,117)
untilTick(A,118)
assert(phase()==3 and word(33)==1, "sprinting to cover")
route="sweep"
for i=1,3 do
    local base=118+(i-1)*96
    untilTick(right,base+48)
    untilTick(left,base+96)
end
assert(word(21)==2 and word(25)==3 and phase()==3, "two live guards")
route=nil
setup()
route="walk"
untilTick(A+up,54)
untilTick(up,84)
corner(right)
untilTick(up,145)
untilTick(A,146)
untilTick(0,150)
assert(phase()==3 and word(33)==1 and word(1)==3, "protected walk")
route=nil
setup()
route="steer"
untilTick(A+up,35)
untilTick(0,62)
assert(word(30)==0 and word(31)==0, "stop after vault")
shot("stop")
untilTick(up+right,91)
sprint(5)
corner(right)
untilTick(up+L,140)
assert(word(33)==1, "diagonal approach")
untilTick(R,148)
shot("right")
untilTick(down+R,164)
untilTick(down,180)
route=nil
hold(0,4)
-- Waiting at the wall costs no health. Backpedalling during a committed
-- turn cannot cancel it. An about-face is queued until its last tic.
setup()
route="reverse"
untilTick(A+up,54)
untilTick(up+L,71)
untilTick(0,220)
assert(travel()==0 and word(1)==3 and word(22)==68, "unsafe staging")
untilTick(B+right,221)
untilTick(down,225)
untilTick(B+down,226)
untilTick(0,241)
assert(travel()==0 and word(1)==3 and word(22)==68 and emu:read32(bearing)==3, "unsafe exit")
untilTick(B+right,242)
untilTick(0,245)
assert(travel()>0, "missed return")
route=nil
hold(6,4)
hold(0,8)
local stopped = travel()
hold(up,8)
assert(stopped>0 and stopped==travel(), "paused turn")
startCombat()
hold(0,6)
assert(travel()==0 and word(1)==3, "reset during turn")
-- Cross the Arcade tread sideways with no front face in view.
hold(8,4)
route="cap"
vault()
sprint(16)
corner(right)
sprint(3)
untilTick(right,66)
shot("rail-side")
untilTick(right,69)
shot("rail-top")
untilTick(right,76)
untilTick(left,107)
route=nil
hold(0,4)
-- An aimed shot before the exposure line must connect immediately.
-- The sleeping guards get their reaction delay when the shot is fired.
retry()
route="early"
untilTick(left,12)
untilTick(A,13)
untilTick(0,56)
untilTick(R,64)
untilTick(R+A,65)
untilTick(R,74)
untilTick(R+A,75)
untilTick(A,79)
untilTick(B+R,80)
untilTick(R,89)
untilTick(right,129)
untilTick(0,131)
untilTick(A+up,141)
untilTick(0,151)
untilTick(up,155)
untilTick(up+L,169)
corner(right)
sprint(1)
assert(word(22)==68 and word(1)==3, "unsafe braking turn")
untilTick(right,185)
untilTick(A,186)
untilTick(0,190)
untilTick(R,198)
assert(word(8)==1 and word(22)==68 and phase()==1, "missing early lock")
shot("early-lock")
untilTick(R+A,199)
assert(word(21)==1 and word(22)==67 and word(9)==3, "early round lost")
untilTick(R,210)
untilTick(R+right,216)
shot("early-hit")
untilTick(R+A,217)
assert(word(21)==0 and word(1)==3, "lock lost at threshold")
route=nil
assert(colors[6253] and colors[12479] and colors[28607], "neon colors")
print(result)
