"""L01 gestures, in seconds from the start of the ambient section."""
from ..ambient import FPS, LENGTH

# Start relative to 1:00 in L01, duration in refreshes, passband and RMS
# in mixer units. Start the motor samples on the trough before the crest.
SOUNDS = {
    'drift':   (1.81,  28, 58, 870, 1.25),
    'turn':    (5.83,  28, 59, 710, 1.24),
    'push':    (7.84,  28, 60, 880, 1.45),
    'pull':    (9.84,  28, 59, 810, 1.27),
    'up':      (11.84, 28, 63, 670, 1.30),
    'down':    (14.85, 28, 62, 580, 1.32),
    'returnA': (19.86, 28, 58, 620, 1.27),
    'returnB': (22.86, 28, 59, 660, 1.46),
    'returnC': (25.87, 28, 59, 900, 1.33),
    'dustA':   (30.87, 28, 52, 730, 1.12),
    'dustB':   (32.87, 28, 52, 700, 1.27),
    'pitA':    (36.87, 58, 40, 570, 1.50),
    'pitB':    (40.87, 58, 39, 560, 1.35),
    'beltA':   (44.87, 58, 57, 680, 1.29),
    'beltB':   (48.87, 58, 55, 720, 1.43),
    'breakup': (51.38, 98, 55, 760, 1.25),
    'groan':   (54.22,123, 77, 750, 1.08),
    'pipe':    (65.57,167, 93, 850, 1.04),
    'reply':   (69.16,127, 81, 820,  .94),
    'whirr':   (78.78,123, 88,1060,  .76),
    'draft':   (86.37,128, 72, 890,  .88),
    'wheelA':  (91.14,141, 44, 670, 1.48),
    'wheelB': (109.36,145, 48, 760, 1.40),
    'gearA':   (98.36,114, 40, 710, 1.13),
    'gearC':  (123.21,126, 41, 820, 1.08),
    'gearD':  (126.32,109, 41, 760, 1.16),
    'clank':  (130.03,127, 50, 890,  .94),
    'chatter':(140.61,116, 50, 840,  .97),
    'rattle': (148.59,166, 55,1080,  .97),
    'ringing':(152.30,154, 90,1110,  .77),
    'callA':  (160.63,145,110, 795,  .97),
    'callB':  (164.40,154,110, 755, 1.13),
    'callC':  (171.12,172,105, 830, 1.10),
    'swish':  (176.83,142, 60, 855,  .92),
    'grind':  (183.05,143, 64, 810, 1.10),
    'sweep':  (190.60,126, 65, 830, 1.02),
    'rasp':   (195.54,123, 70, 895,  .99),
    'wash':   (201.65,153, 75, 760, 1.06),
    'drain':  (209.85,149, 53, 720, 1.08),
    'knockA': (214.67,103, 46, 850, 1.38),
    'knockB': (216.67, 96, 39, 680, 1.26),
    'knockC': (220.67, 95, 39, 500, 1.12),
}


def gestures(occupied):
    plan = []
    end = -1

    def place(t,name):
        nonlocal end
        target = round(t*FPS)
        frame = max(end+1,target)
        while any(k in occupied for k in (frame-1,frame,frame+1)):
            frame += 1
        assert frame-target<=5, (name,t,frame-target)
        end = frame+SOUNDS[name][1]
        assert end<LENGTH
        plan.append((frame,name))

    # Reuse different takes across the motor rise and the answering phrase.
    # As in the master, the upper crest drifts a little later on the return.
    for j in range(69):
        t = .31+.5*j+min(.064,j*.00165)
        if t<11.4:
            pool = ('drift','turn','drift','push','pull','turn','push')
        elif t<16.8:
            pool = ('up',) if t<13.5 else ('down',)
        elif t<29:
            pool = ('returnA','returnC','returnB','returnC','turn')
        else:
            pool = ('dustA','dustB','dustA')
        place(t,pool[j%len(pool)])

    for j in range(16):
        pool = ('pitA','pitB','pitB') if j<9 else ('beltA','beltB','beltA')
        place(34.875+j,pool[j%3])

    # Let individual sounds trail off. The same machine can reappear
    # elsewhere in the room, but its calls and replies keep their spacing.
    for t,name in (
        (51.38,'breakup'),(53.65,'groan'),(56.36,'breakup'),(58.49,'groan'),
        (61.27,'draft'),(65.57,'pipe'),(69.16,'reply'),(72.63,'pipe'),
        (76.04,'draft'),(78.78,'whirr'),(82.5,'reply'),(86.37,'draft'),
        (90.54,'wheelA'),(93.44,'wheelB'),(96.82,'gearA'),(99.28,'gearC'),
        (102.03,'gearD'),(104.44,'gearA'),(107.02,'wheelB'),(110.12,'wheelA'),
        (113.10,'wheelB'),(115.94,'gearD'),(118.37,'gearA'),(121.02,'gearC'),
        (123.58,'gearA'),(126.32,'gearD'),(130.03,'clank'),(133.10,'gearC'),
        (136.02,'chatter'),(138.42,'gearD'),(140.61,'chatter'),(143.54,'clank'),
        (146.10,'chatter'),(148.59,'rattle'),(152.30,'ringing'),(156.04,'whirr'),
        (160.63,'callA'),(164.40,'callB'),(168.04,'whirr'),(171.12,'callC'),
        (174.18,'reply'),(176.83,'swish'),(180.04,'sweep'),(183.05,'grind'),
        (186.02,'wash'),(188.53,'chatter'),(190.60,'sweep'),(193.17,'gearD'),
        (195.54,'rasp'),(198.25,'grind'),(201.65,'wash'),(204.63,'rasp'),
        (207.30,'sweep'),(209.85,'drain'),(212.53,'swish'),
        (215.00,'knockA'),(216.86,'knockB'),(218.86,'knockC'),(220.86,'knockB')):
        place(t,name)
    return plan
