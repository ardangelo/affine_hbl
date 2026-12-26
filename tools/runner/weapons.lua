-- Uses the same symbol bindings, publication sampler and OAM audit as shop_replay.
local A,B,Select,Start,Right,Left,Up,R,L = 1,2,4,8,16,32,64,256,512
local names = {[0]="unarmed", "pistol", "rifle", "shotgun"}
local interval = {10, 6, 18}
local function kit() return emu:read8(weapon) end
local function ammo() return word(2) end
local function reload() return word(4) end
local function recoil() return word(5) end
local function shots() return word(9) end
local function stride() return word(32) end

-- At a flip the next simulation can already be in progress. Sample its
-- completed build one refresh later and photograph it after publication.
hold(0,80)
local previous = last
repeat step(0) until last ~= previous
step(0)
if not handheld then hold(B,4) hold(0,4) end
route="armory"
local pending
local function tic(keys)
    local before, serial = last, sequence
    hold(keys,2)
    assert(before ~= last and (not cost or sequence == serial+1), "missed publication at "..frame)
    if pending then shot(pending) pending=nil end
end
local function capture(name)
    assert(not pending)
    pending=name
    print("PROFILE|POSE|"..name.."|"..(upload and emu:read16(upload+4) or -1))
end

local function cycle(key,id,rounds)
    local frozen=ticks()
    tic(key)
    tic(key) -- a held arrow should only select once
    tic(0)
    assert(ticks()==frozen and kit()==id and ammo()==rounds and reload()==0,
           "failed paused selection "..names[id])
end
local function start(id,showPause)
    tic(Start)
    assert(ticks()==0 and kit()==1 and ammo()==3 and shots()==0 and recoil()==0 and reload()==0,
           "default pistol on reset")
    tic(0)
    tic(Select)
    tic(0)
    if id==0 then cycle(Left,0,0) end
    for i=2,id do cycle(Right,i,3) end
    if showPause then capture(names[id].."-pause") end
    tic(Select)
    assert(ticks()==1 and kit()==id, "pause advanced simulation")
    tic(0)
    assert(ticks()==2, "resume")
end

local function fight(id,cancel)
    start(id,true)
    local name=names[id]
    for i=1,12 do tic(Left) end
    for i=1,20 do tic(R) end
    if id==0 then
        tic(R+A)
        assert(word(8)==0xffffffff and word(29)==0 and shots()==0 and recoil()==0,
               "unarmed trigger")
        tic(R+B)
        tic(R)
        assert(word(8)==0xffffffff and word(29)==0 and ammo()==0 and shots()==0 and
               reload()==0 and recoil()==0 and word(17)==2, "unarmed weapon action")
        capture("unarmed-trigger")
        tic(0)
        return
    end
    assert(word(8)==0 and word(28)==8 and ammo()==3 and shots()==0, "lock "..name)
    if not cancel then capture(name.."-aim") end
    tic(R+A)
    assert(shots()==1 and ammo()==2 and word(17)==1 and recoil()==4, "missed shot "..name)
    if not cancel then capture(name.."-fire") end
    for i=3,0,-1 do
        tic(R)
        assert(recoil()==i, "recoil "..name)
    end
    tic(R+B)
    assert(reload()==0, "reload before B release")
    tic(R)
    assert(reload()==36 and ammo()==2, "reload start "..name)
    if cancel then
        tic(Select)
        tic(0)
        assert(reload()==36, "reload advanced in pause")
        cycle(Right,2,3)
        cycle(Right,3,3)
        cycle(Right,0,0)
        cycle(Right,1,2)
        tic(Select)
        for i=1,37 do tic(0) end
        assert(ammo()==2 and reload()==0 and shots()==1, "free refill on switch")
        tic(Select)
        cycle(Left,0,0)
        return -- next Start must restore the depleted pistol from pause
    end
    for i=35,0,-1 do
        tic(R)
        assert(reload()==i and ammo()==(i==0 and 3 or 2) and shots()==1, "reload "..name)
        if i==30 or i==18 or i==6 then capture(name.."-reload-"..i) end
    end
    -- Let the muzzle rise back to the level pose after reloading.
    for i=1,12 do tic(R) end
    capture(name.."-ready")
    -- Hold the trigger through the zoom threshold, all three accepted
    -- shots, and a dry trigger past the slowest weapon's cooldown.
    for i=1,10 do tic(0) end
    for i=1,4 do tic(R) end
    for i=0,63 do
        tic(R+A)
        local spent=math.min(3,1+i//interval[id])
        assert(shots()==1+spent and ammo()==3-spent, "fire interval "..name)
    end
    assert(recoil()==0, "dry fire "..name)
    capture(name.."-empty")
    tic(0)
end

local function gait(id,sprint)
    start(id,false)
    local label=names[id]..(sprint and "-sprint-" or "-walk-")
    local key=Up+(sprint and L or 0)
    for i=1,4 do
        tic(key)
        assert(word(30)~=1 and word(34)==1, "uncommanded vault "..label)
    end
    tic(A)
    tic(0)
    assert(shots()==0 and word(31)==0, "attach "..label)
    for i=1,20 do
        tic(i==1 and key+A or key)
        assert(word(30)==1, "manual vault "..label)
    end
    -- Approach the opening, command one planted turn, then walk east.
    for i=1,(sprint and 16 or 28) do tic(key) end
    for i=1,8 do
        tic(i==1 and B+Right or 0)
        assert(travel()==i%8, "quarter turn "..label)
        if i==4 then capture(label.."corner") end
    end
    local phases={}
    for i=1,(sprint and 9 or 16) do
        local old=stride()
        tic(key)
        assert(word(30)==(sprint and 3 or 2) and
               stride()==(old+(sprint and 112 or 64))%1024, "stride "..label)
        local phase=stride()>>8
        local pose=upload and emu:read16(upload+4) or -1
        if not phases[phase] then
            capture(label..phase)
            phases[phase]=pose
        end
        assert(phases[phase]==pose, "pose changed within a stride phase "..label)
    end
    tic(0)
end

fight(1,true)
for id=0,3 do
    fight(id,false)
    gait(id,false)
    gait(id,true)
end
print("PROFILE|END")
