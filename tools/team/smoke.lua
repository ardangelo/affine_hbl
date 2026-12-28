-- Right + Start selects the AI partner on the cartridge.
local peak, drops, frames, late, markers = 0, 0, 0, 0, 0
local last, interval
local widths={8,16,32,64, 16,32,32,64, 8,8,16,32}
local heights={8,16,32,64, 8,8,16,32, 16,32,32,64}
local function hold(keys,n,check)
    emu:setKeys(keys)
    for i=1,n do
        emu:runFrame()
        if check then
            local index=emu:read8(display)
            interval=interval+1
            if index~=last then
                frames=frames+1
                if interval>2 then late=late+1; print("PROFILE|LATE|"..frames.."|"..keys) end
                interval=0
                last=index
                drops=math.max(drops,emu:read16(sprites+6))
                if emu:read16(sprites+6)>0 then print("PROFILE|DROP|"..frames.."|"..keys) end
                local rows={}
                for j=0,127 do
                    local addr=0x07000000+j*8
                    local a=emu:read16(addr)
                    if (a & 0x300)~=0x200 then
                        local b=emu:read16(addr+2)
                        local tile=emu:read16(addr+4)&1023
                        if tile==marker then markers=markers+1 end

                        local index=1+4*(a>>14)+(b>>14)
                        local scale=(a&0x300)==0x300 and 2 or 1
                        local width=widths[index]*scale
                        local cost=(a&0x100)~=0 and 10+width*2 or width
                        for k=0,heights[index]*scale-1 do
                            local y=(a+k)&255
                            if y<160 then
                                rows[y]=(rows[y] or 0)+cost
                                peak=math.max(peak,rows[y])
                            end
                        end
                    end
                end
            end
        end
    end
end
hold(0,80)
hold(24,6)
hold(0,10)
emu:screenshot("build/kane/start.png")
last,interval=emu:read8(display),0
hold(256,5,true)
hold(0,30,true)
emu:screenshot("build/kane/fire.png")
hold(64,100,true)
emu:screenshot("build/kane/walk.png")
hold(1,4,true)
hold(0,4,true)
hold(65,4,true) -- a fresh A press with Up vaults from cover
hold(576,72,true)
emu:screenshot("build/kane/advance.png")
-- Pitch up while both actors are at the near limit. The guard
-- should survive the shared row budget even on the widest pose.
hold(24,6)
hold(0,10)
last,interval=emu:read8(display),0
hold(0,13,true)
hold(320,70,true)
emu:screenshot("build/kane/zoom.png")
print(string.format("PROFILE|KANE|%d|%d|%d|%d|%d",frames,late,peak,drops,markers))
assert(peak<=1210 and markers>0 and drops==0)
