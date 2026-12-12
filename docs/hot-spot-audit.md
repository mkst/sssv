# Hot-spot audit (companion to the NPC nav scan plan)

Scope: look for code with the same *shape* of problem as
`overlay2_716900.c` `func_80305368_716A18`: repeated per-frame work, duplicate
entity visits, O(all-animals) scans inside per-animal handlers, or unbounded
grid indexing. This is a research list, not approved changes. Nothing here
should touch the matching build.

Priority is a guess based on call cadence and operation count; confirm each with
`PROFILE_DEMO` before changing anything.

## P0 - Confirmed same class as the nav scan

Only `func_80305368_716A18` (`overlay2_716900.c:162-165`) scans a multi-cell
block without de-duplicating the primary grid registration. Every other
multi-cell scan in the codebase guards with the entity's primary cell/node:

- `overlay2_78E9F0.c:72`, `:225`, `:403`, `:536`, `:851`
  (`node == &animal->collisionGridNodes[0]`)
- `overlay2_707310.c:645`, `:779` (`cell == animal->collisionGridCells[0]`)
- `overlay2_725D10.c:615`, `:659` (same idiom)
- `overlay2_6AE5A0.c:897` (`node == animal->collisionGridNodes`)
- `sssv/collision.c:67-69` (pair de-dup by primary cell)

Implication: the intended idiom is "process each entity only in its primary
cell". Adding that guard to the nav scan is a smaller, more source-consistent
fix than a new seen-set, at the cost of skipping entities whose primary cell is
outside the scanned 2x2 block (which is exactly how the rest of the engine
already behaves). The existing `visited`/`eligible` counters from the profiling
patch are enough to confirm the duplicate rate.

## P1 - O(all animals) scans inside per-animal handlers

These are arguably a bigger structural cost than the grid scan because they are
O(N) per calling animal, i.e. O(N^2) per frame if several species are active.

- `overlay2_78E9F0.c:562` `func_8037E9AC_79005C` (nearest target): loops
  `gNumAnimalsInLevel`, calls `get_ai_behaviour` and `sqrtf` for each candidate
  inside 0x500 range. Called from per-animal handlers of lion, penguin, rat,
  fox, desert fox, hyena, husky, walrus, dog (see `grep` results). Strong
  candidate.
- `overlay2_78E9F0.c:634` `func_8037ED1C_7903CC` (scorpion variant): same shape.
- `overlay2_78E9F0.c:977` `sheep_follow_leader`: loops all animals on a baa
  event. Event-driven, so lower priority, but still O(N).
- `overlay2_707310.c:1080` `find_closest_animal`: loops all animals and calls
  `func_802F8918_709FC8` (region-list intersection) per candidate. Called from
  `func_802F8B4C_70A1FC` and `func_802F8DCC_70A47C` (turret/missile). Cadence
  depends on object update, so confirm first.
- `overlay2_707310.c:1281` `func_802F9178_70A828`: loops all animals looking for
  `MOUSE2`; called from missile logic.
- `overlay2_739290.c:942`: loops all animals and calls `func_80329BAC_73B25C`
  per candidate. That predicate does up to four `func_8033C9CC_74E07C`
  line-of-sight raycasts (and possibly a `func_803233A0_734A50` ray-march), so
  worst case is O(N x 4 raycasts) per invocation. Gated by many conditions, so
  measure before acting.

Suggested profiling: add counters analogous to `ProfileDemoNavScan` for
iterations, distance tests, and `sqrtf`/raycast calls in these functions, then
compare per-species `us/tick`.

## P1 - All-pairs collision pass

- `sssv/collision.c:63-...`: iterates all 40 cells, then a nested node-vs-node
  loop per cell, with category masks and hitbox overlap tests. O(sum(n_c^2)).
  It does de-duplicate pairs via `collisionGridCells[0]`, so this is not the
  same bug as the nav scan, but it is a plausible collision-phase cost. The
  profiler already has `DEMO_COLLISION_RESOLVER`; add per-cell pair counts to
  see whether one crowded cell dominates.

## P2 - Expensive per-candidate raycasts / repeated checks

- `overlay2_707310.c:550` `func_802F705C_70870C`: 3x3 cell scan with primary-cell
  de-dup, but computes `sqrtf` twice and optional `func_8033C9CC_74E07C` ray
  tests per candidate. Effect/explosion-shaped; measure call cadence.
- `overlay2_707310.c:716` `func_802F7940_708FF0`: 3x3 scan with `sqrtf` and up
  to two `func_8033C9CC_74E07C` raycasts per candidate (body and raised body).
  Explosion-triggered, likely low frequency but expensive per call.
- `overlay2_78E9F0.c:596/607`: `get_ai_behaviour` + `sqrtf` per animal in
  `get_nearest_target` (already listed under P1).
- `overlay2_6AE5A0.c:865-...`: loops all 40 cells and calls
  `classify_dynamic_visibility` per primary node. No duplicate visits, but it is
  a per-frame visibility pass; the profiler already has
  `DEMO_DOG_VISIBLE_UPDATE`/visibility detail as a starting point.

## P2 - Latent out-of-bounds / bounds-check-after-use

Not performance, but same "grid index handling" area. Keep any fix
`NON_MATCHING`-only until the matching behaviour is understood.

- `overlay2_6AC6B0.c:67-73`: computes `idx` and dereferences
  `gCollisionGridHeads[idx].next` **before** checking `idx < 0 || idx >= 40`.
  Move the check before the read.
- `overlay2_716900.c:139-149`: the `end_1 > 128` clamp permits row 8, so `idx`
  can reach 40-44 and run past `gCollisionGridHeads[40]` into the
  `D_803DA2F0`/`D_803DA2F4` globals. Already documented in the nav-scan plan.
- `overlay2_716900.c:457`: single-cell lookup
  `(arg0>>10) + ((arg1>>10)*5)` has no range check. Verify callers always pass
  world coordinates; otherwise this can read outside the 40-entry array.
- `overlay2_739290.c:1355`: `(temp_t0>>4) + ((temp_t1>>4)*5)` is used as a grid
  index with no bounds check. Verify caller range.
- `sssv/collision.c:853-862`: indexes the grid with
  `arg0->collisionGridCells[0]`; the `0x7FFF` sentinel is only guarded under
  `BUGFIX`. Confirm whether the matching path can ever see the sentinel.

## Suggested alternatives and improvements

### P0 - nav scan de-duplication

- **A. Primary-node guard (smallest, matches engine idiom).** After
  `animal = var_s5->animal;`, skip unless
  `var_s5 == &animal->collisionGridNodes[0]`. Consistent with the other
  multi-cell scans, but it drops entities whose primary cell is outside the
  scanned 2x2 (which is how the rest of the engine already behaves).
- **B. Min-registered-cell-in-rect (behaviour-preserving).** For each node, find
  the smallest `animal->collisionGridCells[0..3]` that is inside
  `[start_2..end_2] x [start_1..end_1]` and `!= 0x7FFF`, and process only when
  the current `idx` equals it. No scratch state and no skipped straddlers, at
  the cost of up to four compares per node.
- **C. Per-scan seen set.** Open-addressed `Animal*` table with an overflow
  fallback to "process anyway". Most robust, but adds a table and hash cost
  versus A/B.
- **D. Reusable neighbourhood iterator.** Add a `NON_MATCHING`/debug helper
  `for_each_grid_cell(px, pz, range, callback)` that derives cell bounds from
  `(pos ± range) >> 10`, applies the primary-cell guard, and lets future scans
  share one correct implementation.
- **E. Bounds fix (separate change).** Clamp after shifting to the real grid
  (`x: 0..4`, `z: 0..7`) instead of `> 72`/`> 128` before shifting, or add
  `if (idx >= 40) break;` on the `NON_MATCHING` path.
- **Measurement:** use the existing `visited`/`eligible` counters plus a
  duplicate counter to prove the win before/after.

### P1 - O(all-animals) scans

- **A. Cheap-rejection reordering (low risk).** In
  `func_8037E9AC_79005C`, move `get_ai_behaviour` after the self/EVO/
  movement-mode filters and after the `MAX+MIN/2 < 0x500` distance test, so
  table lookups only run for real candidates. Same in
  `func_8037ED1C_7903CC`.
- **B. Memoize `get_ai_behaviour(selfType, otherType)`.** Self type is constant
  for the call and distinct species are far fewer than animals; a small local
  `s16 cache[AID_MAX_ANIMALS]` with a validity flag removes repeated biome/table
  walks.
- **C. Replace O(N) with a grid query.** Derive cell bounds from
  `(xPos ± range) >> 10`, `(zPos ± range) >> 10` (clamped to 0..4 / 0..7),
  iterate those cells with the primary-cell guard, then run the existing
  candidate predicate. Use this for `func_8037E9AC` (0x500),
  `func_8037ED1C` (320), `sheep_follow_leader` (200), `func_802F9178` (0x280),
  and `overlay2_739290.c:942` (129). Range-derived bounds matter: a fixed ±1
  misses targets near cell edges when `range > 1024`.
- **D. `overlay2_739290.c:942` specifically.** It only looks for deactivated
  animals within 129 units, i.e. the observer's own cell plus at most one
  neighbour near an edge. A 2x2 cell query removes the all-animal scan and most
  of the four-raycast `func_80329BAC` calls.
- **E. Early-out with best-so-far.** In closest-target loops, skip candidates
  that cannot beat `best` using the cheap metric before any `sqrtf`/raycast;
  track squared distance and only `sqrtf` once for the winner if the caller
  actually needs the float.

### P1 - collision pair pass

- **A. Measure first.** Add per-cell node counts and pair-test counts to
  `DEMO_COLLISION_RESOLVER`; only optimize crowded cells.
- **B. Cheap prefilter ordering.** Confirm the category mask test runs before
  position math (it does at `collision.c:71`); add an AABB/radius reject using
  `unk34`/`unk36` before the full hitbox path, hoisting repeated `unk34`,
  `unk36`, and `newPosition` reads into locals.
- **C. Skip degenerate cells.** Skip cells with fewer than two nodes and skip
  obviously inactive/deleted entities before pair formation.
- **D. Sweep-and-prune per cell.** If one cell dominates, sort its nodes by one
  axis per frame and stop inner loops on axis separation instead of testing all
  pairs. This is a real algorithmic change; keep it `NON_MATCHING` and verify
  with the demo parity check.
- **E. Keep pair de-dup semantics.** Retain the `collisionGridCells[0]` pair
  rule exactly; changing it alters which collisions fire.

### P2 - expensive checks and out-of-bounds

- **A. `func_802F705C_70870C`:** compare squared distance against
  `var_f28 * var_f28` before the first `sqrtf`; compute `temp_f0` once and reuse
  it in the second branch; only take the root when a hit is possible.
- **B. `func_802F7940_708FF0`:** same squared-distance prefilter, and reorder so
  the cheap `minDistance`/`maxDistance` test runs before the two
  `func_8033C9CC` raycasts.
- **C. Visible-update loop (`overlay2_6AE5A0.c:865`):** no duplicate bug; if it
  profiles hot, add an early frustum/visibility reject before
  `classify_dynamic_visibility`, but keep the per-primary-node iteration.
- **D. Bounds-check-before-use:** in `overlay2_6AC6B0.c:67`, move the
  `idx < 0 || idx >= 40` check above the `gCollisionGridHeads[idx].next` read.
- **E. Shared grid-index helper:** add a `NON_MATCHING`/debug-only
  `grid_cell_index(x, z)` returning a sentinel for out-of-range coordinates, use
  it in `overlay2_716900.c:457`, `overlay2_739290.c:1355`, and
  `overlay2_6AC6B0.c:67`, and add `SSSV_ASSERT(idx < 40)` in debug builds.
- **F. `collisionGridCells[0] == 0x7FFF`:** audit whether the matching path can
  reach `check_collision_against_animals_6C8C7C` with the sentinel; if so, add a
  `NON_MATCHING` guard mirroring the existing EU `BUGFIX` check instead of
  indexing `gCollisionGridHeads[0x7FFF]`.

### Cross-cutting

- Keep every change behind `NON_MATCHING` (and `PROFILE_DEMO` for counters); the
  matching build must still verify `sssv.us.sha1`.
- Add the reusable neighbourhood helper only in `NON_MATCHING`/debug code so the
  clamp and primary-cell logic is not re-derived per function.
- Validate each experiment with `compare_demo_profile.py` parity lines plus
  `DEMO_NPC_GRID_SCAN`/new counters, and revert anything without a measurable
  delta.

## Suggested order

1. Finish the nav-scan A/B (P0) with the existing counters.
2. Add lightweight counters for `func_8037E9AC_79005C` / `func_8037ED1C_7903CC`
   (P1) and see whether nearest-target scans or the nav scan dominate.
3. Profile the collision pair pass before considering any structural change.
4. Treat the OOB items as separate `NON_MATCHING` safety work, not mixed with
   performance changes.

## Measured results in Pinball Blizzard

The GCC `-Os` baseline uses `PROFILE_DEMO=1 DEMO_LEVEL=arctic`.
Two runs of the same ROM produced byte-identical 1,902-tick captures. The
table describes the 1,901 gameplay ticks after the startup tick.

| Work | Median | p95 |
|---|---:|---:|
| Whole frame build | 26.67 ms | 35.88 ms |
| Animal update and drawing | 13.28 ms | 16.83 ms |
| All-pairs collision pass | 4.33 ms | — |
| NPC navigation | 3.39 ms | 6.88 ms |
| Navigation grid scan | 1.77 ms | 4.84 ms |
| Navigation AI state logic | 1.22 ms | 2.74 ms |
| NPC movement | 2.78 ms | 6.19 ms |
| Movement collision resolver | 2.23 ms | 5.44 ms |
| Particles | 2.27 ms | 5.72 ms |

Navigation and movement are inside the animal phase. The grid scan and AI
state logic are inside navigation, and resolver calls are included in
movement. These rows should not be added together. The nearest-target routine
ran only 38 times in the full replay, and the scorpion variant did not run.

## Rejected optimization experiments

All three experiments were tested separately against the Arctic baseline
and removed from the source. Recorded controller inputs matched throughout
each run. For the closest workload comparison, use the prefix before the
first recorded command-count or player-position difference. The first
difference locates divergence without establishing its cause.

| Experiment | Measured effect | First recorded difference |
|---|---|---|
| Skip collision outer nodes whose primary cell comes later | Median candidate pairs fell from 1,204 to 900 in the comparable prefix. Median paired savings were 0.017 ms in collision and 0.001 ms for the whole frame. | Layer display-list count at tick 1191. Hitbox-test counts matched through that prefix. |
| Cache the last AI behavior lookup in each navigation scan | 43,860 hits (55.4%). In the comparable prefix, the median paired grid scan was 0.054 ms slower and frame build was 0.29 ms slower, including cache counters. | Main display-list count at tick 1104. |
| Keep the first in-range grid registration and skip repeats | Grid scan p95 improved from 4.28 to 3.49 ms in the comparable prefix, with 124 vs. 117 over-budget frames. Across the full run, frame build median was 26.67 ms in both builds, and over-budget frames rose from 185 to 193. | Main display-list count at tick 1102, then player position at 1523. |

The broad hotspots are established. The measurements do not yet attribute
the all-pairs collision time to the broad-phase tests, hitbox routines, or
collision response. Splitting those costs would test whether the 4.33 ms
median is concentrated in a routine that can be made cheaper. For navigation,
the expensive part changes with the tick. The worst measured tick spent
5.09 ms in one NPC's state-1 update, while most of the other slow navigation
ticks were dominated by the grid scan.
