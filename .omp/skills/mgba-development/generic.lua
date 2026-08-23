MGBA_ADAPTER = {
    probes = {
        frame = function(context)
            return context.emu:currentFrame()
        end,
    },
    actions = {
        hold_mask = function(context, args)
            local mask = assert(tonumber(args.mask))
            local count = assert(tonumber(args.count))
            context.emu:setKeys(mask)
            for _ = 1, count do context.emu:runFrame() end
            context.emu:clearKey(mask)
        end,
    },
}
