# NPC navigation grid-scan optimization plan

Target: `src.us/overlay2_716900.c:150` (`func_80305368_716A18`), reached every
frame per active animal through `func_80309F38_71B5E8`.

Goal: reduce duplicate work in the collision-grid neighbourhood scan. This is a
performance experiment only. The matching ROM must stay byte-identical.

## Constraints

- The matching build (`make`, default `VERSION=us`) must still pass
  `sha1sum --check sssv.us.sha1`. Do not touch the matching code path.
- All optimization code goes behind a compile-time gate (prefer
  `#ifdef NON_MATCHING`), so `make` output is unchanged and
  `make NON_MATCHING=1` selects the experiment.
- Do not change `Animal`/`Entity`/`CollisionNode` layout. A new visited field
  would shift offsets across overlays and risk save/behaviour changes.
- Keep the change narrow. This is not a refactor of the AI logic.

## What the scan does today

- `gCollisionGridHeads[40]` is a 5x8 uniform grid (`sssv/collist2.c:9`).
- Each entity is linked into up to four cells via its embedded
  `collisionGridNodes[4]` (`collist2.c:139-153`).
- The scan at `overlay2_716900.c:150-251` covers at most a 2x2 block of cells
  (the ±1-tile margin at lines 118-140 is only ±64 units, while a cell is
  1024 units).
- When an entity sits near a cell corner, the scan encounters the same
  `Animal*` 2-4 times. Distance and AI classification are recomputed each time:
  - `ABS(dx)+ABS(dz)` at lines 161/187,
  - `func_80362B00_7741B0` / `can_swim` / `func_80362B60_774210` at line 181,
  - `get_ai_behaviour` at line 184.
- `func_80305250_716900` only de-dupes entries that make the top-2 list
  (`:50-57`), and only after that work has already been done. Entities that do
  not make the list are re-evaluated on every cell they appear in.

This is duplication inside one observer's scan, not A->B/B->A across animals.
Each observer has its own position, `aiFlags`, `navTarget`, and reset lists, so
cross-animal results cannot be shared.

## Step 1 - Baseline and finer measurement

The existing harness measures the whole navigation call
(`DEMO_NPC_NAVIGATION`, `src.us/debug/demo.c:223`). First confirm that budget,
then split out the grid scan so the optimization has a targeted metric.

1. Build and capture baseline with the existing workflow:
   `make --jobs PROFILE_DEMO=1`
   (inside the project container, `docker exec sssv make --jobs PROFILE_DEMO=1`).
2. Replay the same demo, dump the capture, and summarize with
   `python3 tools/compare_demo_profile.py <capture>`. Record
   `NPC navigation and AI` median/p95 and the `Animal update and drawing` phase.
3. Add one detail bucket, `DEMO_NPC_GRID_SCAN`, and instrument only
   `func_80305368_716A18`:
   - `src.us/debug/demo.h`: append the enum value before `DEMO_DETAIL_COUNT`.
   - `tools/compare_demo_profile.py`: append the matching label to `DETAILS`.
   - `src.us/overlay2_716900.c`: under `#ifdef PROFILE_DEMO`, capture
     `profile_demo_detail_begin()` at function entry and call
     `profile_demo_detail_end(DEMO_NPC_GRID_SCAN, start)` before return.
   - This instrumentation is compiled out of the matching build.
4. Re-capture to get the per-scan baseline (us/frame and us/call, active
   ticks). Keep the raw capture for A/B comparison.

Caveat: adding a detail field changes `ProfileDemoFrame`, so regenerate the
capture with the updated build; the reader already sizes records from the file,
but stale captures will be rejected by the size/tick checks.

Caveat: `PROFILE_DEMO` always uses `build/profile-demo-$(COMPILER)` regardless
of `NON_MATCHING`, and the Makefile does not track flag changes. Clean that
build directory (or `make clean`) when switching between
`PROFILE_DEMO=1` and `PROFILE_DEMO=1 NON_MATCHING=1`, otherwise stale objects
will mix the two configurations.

## Step 2 - Candidate approaches

### A. Per-scan seen set (recommended)

Keep a small local open-addressed table of `Animal*` seen during this call:

```
Animal *seen[64];
// zero/clear per call (or use a generation tag)
for each node:
    if (seen_insert(seen, animal) == ALREADY_SEEN) continue;
    ... existing distance/classification/insert ...
```

- No struct layout change.
- O(1) average lookup, bounded size.
- If the table fills, fall back to processing the node (correctness preserved,
  just less dedupe). Size 64 is far above the realistic candidates in a 2x2
  scan; tune after measuring.
- Behaviour-preserving: the first encounter for a given entity is unchanged;
  later encounters recompute identical values from unchanged positions and
  globals, and the insertion routine is idempotent for the same distance.

### B. Min-registered-cell owner (no scratch storage)

Process a node only when the current `idx` equals the smallest value among the
entity's `collisionGridCells[0..3]` that lies inside the scanned rectangle; skip
otherwise. Each entity is then handled exactly once by construction.

- No per-scan table and no struct change.
- Relies on `collisionGridCells` being current during the AI pass and on every
  scanned list node actually being registered in that array.
- Up to four extra compares per node; more logic to get right than A.

### C. Visited stamp on the entity (rejected for now)

A `u32 lastScanId` on `Animal`/`Entity` would be the cheapest runtime option,
but it changes struct offsets/sizes and touches every overlay and allocation
path. Not worth it for this experiment.

### D. Memoize `get_ai_behaviour(typeA, typeB)` (follow-up)

The lookup is a pure table read (`sssv/aidata.c:8`, biome + direction-dependent
tables). A tiny per-scan or per-frame memo could remove repeated table walks,
but keep this separate from the dedupe change so each effect is measurable.

## Step 3 - Implement

Recommended first patch: approach A, gated by `NON_MATCHING`, with the fine
grained `PROFILE_DEMO` probe from Step 1.

- Add the seen-set helper/file-local state inside `func_80305368_716A18` only
  (a small static helper is fine, but keep it out of the matching build).
- Place the dedupe check immediately after `animal = var_s5->animal;` at line
  154, before touching `unk16C`, distance, or behaviour calls.
- Do not reorder the remaining switch/case logic.
- Keep the matching path textually untouched, including the existing loop shape.
- Optionally, separately and still under `NON_MATCHING`, clamp the z loop to
  row 7 before shifting. The current `end_1 > 128` clamp permits row 8, so
  `idx` can reach 40-44 and read `D_803DA2F0`/`D_803DA2F4` past the 40-entry
  array (see `variables.us.h:467` and `collist2.c:9`). Treat this as a separate
  safety fix, not part of the performance change, and never change it in the
  matching build.

## Step 4 - Validate

1. Matching build unchanged:
   - `make --jobs` (or `docker exec sssv make --jobs`) must still verify
     `sssv.us.sha1`.
   - Confirm the generated matching object for `overlay2_716900.c` is
     unaffected (e.g. compare `build/src.us/overlay2_716900.c.o` before/after,
     or just the SHA1 check).
2. Experiment builds:
   - `make --jobs NON_MATCHING=1`
   - `make --jobs PROFILE_DEMO=1 NON_MATCHING=1`
3. Replay the demo with both baseline and optimized captures and compare:
   - `python3 tools/compare_demo_profile.py <baseline> <optimized>`
   - Expect the `main/layer commands`, `input`, and `player X/Z` parity lines to
     stay "matches on every tick". Dedupe is behaviour-preserving, so gameplay
     state should not diverge.
   - Expect a drop in `DEMO_NPC_GRID_SCAN`, and ideally in
     `NPC navigation and AI`. If the scan is not actually hot, stop and report
     rather than keeping a speculative change.
4. Gameplay sanity: a level with many animals near cell boundaries; verify
   animals still acquire, flee, herd, and attack as before (compare against the
   matching build visually or via the demo replay).

## Step 5 - Decide and clean up

- If the profile improvement is real and the demo parity lines stay clean, keep
  the dedupe behind `NON_MATCHING` and document the flag in the commit message.
- If there is no measurable win, revert the experiment (including the extra
  detail bucket if not useful) and keep the profiling harness as-is.
- Do not commit the scratch captures or the plan's temporary measurements.

## Open questions

- Confirm `PROFILE_DEMO=1 NON_MATCHING=1` is a supported combination for the
  capture harness (both are independent `ifeq` blocks in the Makefile).
- Seen-set size: start at 64 with overflow fallback, then tune to the measured
  candidate count.
- Whether the z-bound clamp should ship as a `NON_MATCHING` safety fix in the
  same experiment or a separate change.
