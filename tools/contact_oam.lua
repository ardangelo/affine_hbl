-- Measure nontransparent footprint extents on the published OBJ page.
-- Include affine masks and clipped stream fragments, independent of where
-- the two packs keep the static shadow tiles. Mode 2 uses 1D 4bpp mapping.
local function contactMasks(number)
    local ink = {}
    for i=0,127 do
        local addr = 0x07000000+i*8
        local a,b,c = emu:read16(addr),emu:read16(addr+2),emu:read16(addr+4)
        if a & 0x300 ~= 0x200 and a & 0xc00 == 0x400 and c >> 12 == 1 then
            local k = 1 + (a>>14)*4 + (b>>14)
            local w,h = widths[k],heights[k]
            local scale = a & 0x300 == 0x300 and 2 or 1
            local vram = 0x06010000+(c & 1023)*32
            local pa,pd = 256,256
            if a & 0x100 ~= 0 then
                local m = 0x07000006+((b>>9)&31)*32
                pa,pd = emu:read16(m),emu:read16(m+24)
                assert(emu:read16(m+8)==0 and emu:read16(m+16)==0, "rotated floor mask")
            end
            local l,t,r,d = 240,160,-1,-1
            for y=0,h*scale-1 do
                local sy = (a+y)&255
                local v = h//2 + (y-h*scale//2)*pd//256
                if sy<160 and v>=0 and v<h then
                    for x=0,w*scale-1 do
                        local sx = (b+x)&511
                        local u = w//2 + (x-w*scale//2)*pa//256
                        if a & 0x100 == 0 and b & 0x1000 ~= 0 then u=w-1-u end
                        if sx<240 and u>=0 and u<w then
                            local tile = (v//8)*(w//8)+u//8
                            local byte = emu:read8(vram+32*tile+4*(v%8)+(u%8)//2)
                            if (byte >> (4*(u%2))) & 15 ~= 0 then
                                ink[sy] = ink[sy] or {}
                                ink[sy][sx] = true
                                l,t = math.min(l,sx),math.min(t,sy)
                                r,d = math.max(r,sx),math.max(d,sy)
                            end
                        end
                    end
                end
            end
            if r>=l then
                print(string.format("PROFILE|MASK|%d|%d|%d|%d|%d",number,l,t,r,d))
            end
        end
    end
    -- Report the union of visible runs. Adjacent boxes alone cannot
    -- distinguish an ellipse from a chain of overlapping discs.
    for y,row in pairs(ink) do
        local x=0
        while x<240 do
            if row[x] then
                local left=x
                repeat x=x+1 until not row[x]
                print(string.format("PROFILE|INK|%d|%d|%d|%d",number,y,left,x-1))
            else
                x=x+1
            end
        end
    end
end
