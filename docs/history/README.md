# Renderer decisions and measurements

Historical results for the four-room Doorway fixture. For the current Last Copy targets see [verification](../testing.md).

These results use Doorway with all eight authored actors, lighting and full-width optional shadows enabled. The reference build is `0dc1eb1`. The [verification guide](../testing.md) lists the commands and acceptance rules. The original experimental write-ups are available through `git show 0dc1eb1:docs/sprite-rewrite.md` and `git show 0dc1eb1:docs/wall-experiments.md`.

## Keep one shared two-refresh budget

A forced split between geometry and everything else would give each pass 280,896 cycles. The original level walk measured a geometry peak of 285,666 cycles and a separate remaining-work peak of 212,079. Sharing the interval lets one pass borrow time from the other.

| Production route in mGBA | Reference FPS | Consolidated FPS | Consolidated gaps of 2 / 3 refreshes |
| --- | ---: | ---: | ---: |
| Level 60° | 29.86 | 29.86 | 239 / 0 |
| Narrow 30° | 29.86 | 29.86 | 254 / 0 |
| Wide 90° | 29.86 | 29.86 | 247 / 0 |
| Approach and strafe | 29.86 | 29.86 | 109 / 0 |
| Pitch down and advance | 29.03 | 29.03 | 165 / 10 |

The uncapped developer build reached 42.77 FPS level and 30.27 FPS strafing. Earlier experiments gained under one FPS on the level walk by removing shadows. Even an empty pool averaged 53.37 FPS. We kept the actors, free pitch and lighting.

The 96 stress paths include close masks and extreme viewing angles. Fewer intervals ran late overall after consolidation. The longest stalls still cost five refreshes.

| Publication gap | Reference | Consolidated |
| --- | ---: | ---: |
| 2 | 19,772 | 19,854 |
| 3 | 704 | 647 |
| 4 | 13 | 14 |
| 5 | 5 | 6 |

## Keep actor admission atomic

The 32-slot pool is a simulation limit. On a stationary 90° view with the crowd ten units ahead, walls cost 572 OBJ cycles per row. At eight requested actors the aligned arrangement admitted five at 1,198 cycles. Staggering them across two bands admitted all eight at 1,208. At 32 requested actors the same layouts admitted five and ten. Space actors in height or depth when designing encounters.

Across 30,000 seeded views, 4,945 had allocation drops. The renderer counted 8,863 line failures, 57 tile failures, 52 entry failures and zero matrix failures. A busy line usually runs out first. Shadows are optional and attempted last. The mask tests independently checked 82,863 opaque samples with zero missing or leaked pixels.

## Keep a single software aperture

The hardware has two affine backgrounds. Joined wall strips can free the back layer for a more detailed view into C. When that route is unavailable, a single prelit texture contains the more distant C and D surfaces. It shares a writable tile reservation with the terminal D view. This frees OBJ storage for actors and avoids storing whole room views.

## Recover memory without shrinking the frame

| Production build | Free EWRAM | Space below 28 KiB IWRAM boundary |
| --- | ---: | ---: |
| Reference | 2,804 B | 56 B |
| Consolidated | 7,536 B | 276 B |

The runtime leaves the unused validation graph out of the linked image. Geometry and sprites share temporary storage, and palette pages contain their own effects. The net EWRAM gain is 4,732 bytes after code and alignment changes. Future gameplay still needs explicit budgets. Check the [actual link](../gba.md) after every layout change.
