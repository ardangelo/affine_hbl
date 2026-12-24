-- Symbol addresses and output directory are supplied by measure.py.
local function word(index) return emu:read32(status + index*4) end
local function ticks() return word(10) end
local function phase() return word(0) end
local function shot(name)
    if not cost then emu:screenshot(out.."/"..name..".png") end
end
local frame, last = 0, nil
local route, sequence = nil, 0
local function step(keys)
    emu:setKeys(keys)
    emu:runFrame()
    frame = frame + 1
    assert(frame < 3200, "encounter timeout")
    local index = emu:read8(display)
    if cost and sequence ~= emu:read16(cost+4) then
        sequence = emu:read16(cost+4)
        if route then
            print("PROFILE|COST|"..route.."|"..sequence.."|"..(emu:read16(cost)*64).."|"..
                  (emu:read16(cost+2)*64))
        end
    end
    if route and not cost and index ~= last then
        print("PROFILE|FLIP|"..route.."|"..frame.."|"..ticks().."|"..phase().."|"..
              emu:read16(sprites+14).."|"..emu:read16(sprites+26))
    end
    if route then
        assert(emu:read16(sprites+6)==0, "actor dropped")
        -- Even charging all 64 HUD tiles to one row must fit the OBJ budgets.
        assert(emu:read16(sprites+14)+64*8<=1210, "OBJ row budget")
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
untilTick(32,12)
untilTick(0,18)
shot("lock")
assert(word(8)==0, "aim lock")
untilTick(0,38)
shot("warning")
untilTick(128,56)
shot("block")
assert(word(14)>0 and word(1)==3, "blocked shot")
untilTick(0,65)
shot("watch")
untilTick(1,68)
shot("fire")
untilTick(1,77)
assert(phase()==1, "intake")
untilTick(0,85)
shot("push")
untilTick(2,105)
shot("reload")
assert(word(4)>0, "reload")
untilTick(0,127)
assert(word(2)==3, "magazine")
route="crossing"
untilTick(64,182)
shot("gate")
while phase()==2 do step(64) end
assert(phase()==3, "turbines")
route="turbines"
local start=ticks()
untilTick(0,start+5)
shot("turbines")
untilTick(16,start+18)
untilTick(1,start+30)
assert(word(21)==0, "right guard")
untilTick(160,start+54)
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
while phase()~=3 do step(64) end
route="sweep"
start=ticks()
untilTick(16,start+18)
for i=1,4 do
    local base=start+18+(i-1)*72
    untilTick(32+128,base+36)
    untilTick(16,base+72)
end
assert(word(21)==2 and word(25)==3 and phase()==3, "two live guards")
print(result)
