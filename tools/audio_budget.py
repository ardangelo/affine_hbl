"""Space and time allocated to sound in a two-refresh Last Copy update."""

EWRAM_BYTES = 24 * 1024
IWRAM_BYTES = 1152
CYCLES = 4000
FRAME_CYCLES = 2 * 280896


def check_preparation(label, peak):
    remaining = FRAME_CYCLES - peak
    if remaining < CYCLES:
        raise ValueError(f"{label}: {peak} preparation cycles leave {remaining}, "
                         f"need {CYCLES} for audio before transfers")
