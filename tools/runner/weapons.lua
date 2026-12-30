-- Uses the same symbol bindings, publication sampler and OAM audit as shop_replay.
local A,B,Select,Start,Right,Left,Up,R,L = 1,2,4,8,16,32,64,256,512
local names = {[0]="unarmed", "pistol", "rifle", "shotgun", "subgun"}
local capacity = {[0]=0,15,30,5,30}
local duration = {50,71,60,41}
local beats = {{7,19,36},{11,32,50},{12,30,47},{8,23,34}}
local period = {10,12,24,3}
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
    assert(ticks()==0 and kit()==1 and ammo()==15 and shots()==0 and recoil()==0 and reload()==0,
           "default pistol on reset")
    tic(0)
    tic(B+Select)
    tic(0)
    if id==0 then cycle(Left,0,0) end
    for i=2,id do cycle(Right,i,capacity[i]) end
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
    local size=capacity[id]
    assert(word(8)==0 and word(28)==8 and ammo()==size and shots()==0, "lock "..name)
    if not cancel then capture(name.."-aim") end
    tic(R+A)
    assert(shots()==1 and ammo()==size-1 and word(17)<2 and recoil()==4, "missed shot "..name)
    if not cancel then capture(name.."-fire") end
    for i=3,0,-1 do
        tic(R)
        assert(recoil()==i, "recoil "..name)
    end
    tic(B)
    tic(0)
    assert(reload()==0, "B alone reloaded "..name)
    tic(R+B)
    local n=duration[id]
    assert(reload()==n and ammo()==size-1, "reload start "..name)
    if cancel then
        tic(B+Select)
        tic(0)
        assert(reload()==n, "reload advanced in pause")
        for i=2,4 do cycle(Right,i,capacity[i]) end
        cycle(Right,0,0)
        cycle(Right,1,14)
        tic(Select)
        for i=1,n+1 do tic(0) end
        assert(ammo()==14 and reload()==0 and shots()==1, "free refill on switch")
        tic(B+Select)
        cycle(Left,0,0)
        return
    end
    for i=1,n do
        tic(R)
        assert(reload()==n-i and ammo()==(i==n and size or size-1) and shots()==1, "reload "..name)
        for j,t in ipairs(beats[id]) do
            if i==t then capture(name.."-reload-"..j) end
        end
    end
    for i=1,12 do tic(R) end
    assert(word(28)==8, "resume sight "..name)
    capture(name.."-ready")
    -- Hold automatic weapons and tap the semi-autos at their exact cadence.
    local delay=period[id]
    for i=0,(size*delay)//2+16 do
        local pressed=id==2 or id==4 or i%(delay//2)==0
        tic(pressed and R+A or R)
        local spent=math.min(size,1+(2*i)//delay)
        assert(shots()==1+spent and ammo()==size-spent, "fire interval "..name.." "..i.." "..shots())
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
for id=0,4 do
    fight(id,false)
    gait(id,false)
    gait(id,true)
end
print("PROFILE|END")
