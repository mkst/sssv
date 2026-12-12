"""Summarize one or compare two raw SSSV demo captures dumped by GDB."""

import argparse
import re
import statistics
import struct
from pathlib import Path

TICKS_PER_USEC = 46.875
FULL_DEMO_COUNTS = (930, 1334, 1902)
ANIMAL_FIELDS = 6
NAV_SCAN_FIELDS = 8
AUDIT_FIELDS = 15
NAV_PHASE_FIELDS = 7
COLLISION_DETAIL_FIELDS = 6
FRAME_THREAD_FIELDS = 7
FRAME_AUDIO_FIELDS = 6
SPECIES_RECORD = struct.Struct(">3I")
AUDIO_BUILD_RECORD = struct.Struct(">15I")
LEGACY_AUDIO_BUILD_RECORD = struct.Struct(">11I")
LEGACY_PHASES = ("Render setup", "Opaque world", "Translucent world")
PHASES = (
    "Frame preparation",
    "Render setup",
    "Starfield and frame state",
    "Water and map update",
    "Collision and animation",
    "Particles",
    "Tails and viewport",
    "Animal update and drawing",
    "Object draw and replay",
    "Opaque world",
    "Water display list",
    "Translucent world",
    "Effects and HUD",
    "Camera terrain scan",
    "Frame tail",
)

DETAILS = (
    "NPC navigation and AI",
    "NPC movement",
    "NPC idle and damage",
    "Player movement",
    "Player state update",
    "Collision resolver (nested)",
    "Dog visible update and pose",
    "Dog model display list",
    "Dog shadow and spheres",
)


def load_capture(path):
    data = path.read_bytes()
    for phases, extra_fields, fallback_first in (
        (PHASES, ANIMAL_FIELDS + len(DETAILS) + NAV_SCAN_FIELDS + AUDIT_FIELDS + NAV_PHASE_FIELDS + COLLISION_DETAIL_FIELDS + 5 + FRAME_THREAD_FIELDS + FRAME_AUDIO_FIELDS, 192),
        (PHASES, ANIMAL_FIELDS + len(DETAILS) + NAV_SCAN_FIELDS + AUDIT_FIELDS + NAV_PHASE_FIELDS + COLLISION_DETAIL_FIELDS + 5 + FRAME_THREAD_FIELDS, 192),
        (PHASES, ANIMAL_FIELDS + len(DETAILS) + NAV_SCAN_FIELDS + AUDIT_FIELDS + NAV_PHASE_FIELDS + COLLISION_DETAIL_FIELDS + 5, 192),
        (PHASES, ANIMAL_FIELDS + len(DETAILS) + NAV_SCAN_FIELDS + AUDIT_FIELDS + NAV_PHASE_FIELDS + COLLISION_DETAIL_FIELDS + 1, 192),
        (PHASES, ANIMAL_FIELDS + len(DETAILS) + NAV_SCAN_FIELDS + AUDIT_FIELDS + NAV_PHASE_FIELDS + COLLISION_DETAIL_FIELDS, 192),
        (PHASES, ANIMAL_FIELDS + len(DETAILS) + NAV_SCAN_FIELDS + AUDIT_FIELDS + NAV_PHASE_FIELDS, 192),
        (PHASES, ANIMAL_FIELDS + len(DETAILS) + NAV_SCAN_FIELDS + AUDIT_FIELDS, 192),
        (PHASES, ANIMAL_FIELDS + len(DETAILS) + NAV_SCAN_FIELDS, 192),
        (PHASES, ANIMAL_FIELDS + len(DETAILS), 192),
        (PHASES, ANIMAL_FIELDS, 192),
        (PHASES, 0, 192),
        (LEGACY_PHASES, 0, 32),
    ):
        record = struct.Struct(f">{6 + len(phases) + extra_fields}I")
        fallback_count = 96 if phases == LEGACY_PHASES else 3888 // record.size
        count, remainder = divmod(len(data), record.size)
        if remainder or count not in (*FULL_DEMO_COUNTS, fallback_count):
            continue
        frames = list(record.iter_unpack(data))
        first = fallback_first if count == fallback_count else 1
        if [frame[0] for frame in frames] == list(range(first, first + count)):
            return phases, frames

    raise ValueError(f"{path}: capture has an unexpected format, size, or tick sequence")


def summaries(phases, frames):
    values = []
    for frame in frames:
        tick, total = frame[:2]
        times = frame[2:2 + len(phases)]
        other = total - sum(times)
        if other < 0 or (phases == PHASES and other != 0):
            raise ValueError(f"Tick {tick}: frame and phase timings disagree")
        values.append((total, *times, other) if phases == LEGACY_PHASES else (total, *times))

    results = []
    for samples in zip(*values):
        ordered = sorted(samples)
        p95 = ordered[(95 * len(ordered) + 99) // 100 - 1]
        results.append(tuple(value / TICKS_PER_USEC for value in (statistics.median(ordered), p95, ordered[-1])))
    return results


def format_summary(summary):
    return " / ".join(f"{value:.0f}" for value in summary)


def print_animals(frames, species_path):
    animal_start = 2 + len(PHASES)
    detail_start = animal_start + ANIMAL_FIELDS
    if len(frames[0]) < detail_start + 4:
        return

    timings = []
    processed = []
    with_matrix = []
    for frame in frames:
        movement, handler, visibility, grid, count, matrices = frame[animal_start:detail_start]
        outer = frame[2 + PHASES.index("Animal update and drawing")]
        remainder = outer - movement - handler - grid
        if remainder < 0 or visibility > handler:
            raise ValueError(f"Tick {frame[0]}: nested animal timings disagree")
        timings.append((movement, visibility, handler - visibility, grid, remainder))
        processed.append(count)
        with_matrix.append(matrices)

    print(f"\nAnimal work (median {statistics.median(processed):g} processed, "
          f"{statistics.median(with_matrix):g} emitted model matrices per tick)")
    print(f"{'Phase (us)':<28} {'Median / p95 / max':>26}")
    for label, samples in zip(("Shared movement", "Handler visibility", "Other handler work",
                               "Lights and grid update", "Loop and preparation"), zip(*timings)):
        ordered = sorted(samples)
        p95 = ordered[(95 * len(ordered) + 99) // 100 - 1]
        summary = tuple(ticks / TICKS_PER_USEC for ticks in (statistics.median(ordered), p95, ordered[-1]))
        print(f"{label:<28} {format_summary(summary):>26}")

    nav_start = detail_start + len(DETAILS)
    if len(frames[0]) >= nav_start + 4:
        print(f"\n{'Movement and dog detail (us)':<30} {'Median / p95 / max':>26} {'Active ticks':>12}")
        for label, samples in zip(DETAILS, zip(*(frame[detail_start:nav_start] for frame in frames))):
            ordered = sorted(samples)
            p95 = ordered[(95 * len(ordered) + 99) // 100 - 1]
            summary = tuple(ticks / TICKS_PER_USEC for ticks in (statistics.median(ordered), p95, ordered[-1]))
            active = sum(ticks != 0 for ticks in samples)
            print(f"{label:<30} {format_summary(summary):>26} {active:12d}")

    audit_start = nav_start + NAV_SCAN_FIELDS
    if len(frames[0]) >= audit_start + 4:
        rows = [(frame[0], frame[detail_start], *frame[nav_start:audit_start]) for frame in frames]
        columns = tuple(zip(*rows))
        print("\nNavigation collision-grid scan")
        print(f"Median per tick: {statistics.median(columns[3]):g} scans, "
              f"{statistics.median(columns[4]):g} nodes visited, "
              f"{statistics.median(columns[5]):g} eligible")
        print(" Tick   AI us Grid us  Scans  Nodes Eligible  Slow NPC   us Nodes Eligible")
        for row in sorted(rows, key=lambda item: item[1], reverse=True)[:10]:
            tick, ai, grid, scans, visits, eligible, slow, slow_visits, slow_eligible, npc = row
            print(f"{tick:5d} {ai / TICKS_PER_USEC:7.0f} {grid / TICKS_PER_USEC:7.0f} "
                  f"{scans:6d} {visits:6d} {eligible:8d} {npc:9d} "
                  f"{slow / TICKS_PER_USEC:4.0f} {slow_visits:5d} {slow_eligible:8d}")

    nav_phase_start = audit_start + AUDIT_FIELDS
    if len(frames[0]) >= nav_phase_start + 4:
        audits = tuple(zip(*(frame[audit_start:nav_phase_start] for frame in frames)))
        print("\nHotspot audit")
        print(f"Navigation registrations per tick (median): {statistics.median(audits[0]):g} repeat visits, "
              f"{statistics.median(audits[1]):g} visits with primary cell outside scan")
        for name, offset in (("Nearest target", 2), ("Scorpion target", 6)):
            cycles, calls, visited, roots = map(sum, audits[offset:offset + 4])
            average = f"{cycles / TICKS_PER_USEC / calls:.1f} us/call" if calls else "inactive"
            print(f"{name}: {calls} calls, {visited} slots visited, {roots} square roots, {average}")
        cycles, pairs, hitboxes, cells, peak_pairs = audits[10:]
        slowest = max(range(len(frames)), key=cycles.__getitem__)
        print(f"All-pairs collision (median): {statistics.median(cycles) / TICKS_PER_USEC:.0f} us, "
              f"{statistics.median(pairs):g} pairs, {statistics.median(hitboxes):g} hitbox tests")
        print(f"Slowest collision tick {frames[slowest][0]}: {cycles[slowest] / TICKS_PER_USEC:.0f} us, "
              f"{pairs[slowest]} pairs, busiest cell {cells[slowest]} ({peak_pairs[slowest]} pairs)")

    collision_detail_start = nav_phase_start + NAV_PHASE_FIELDS
    if len(frames[0]) >= collision_detail_start + 4:
        rows = [frame[nav_phase_start:collision_detail_start] for frame in frames]
        print("\nNavigation phases (us)")
        for name, samples in zip(("Region handling", "Grid scan (whole call)", "Target distance", "AI state logic"), zip(*rows)):
            ordered = sorted(samples)
            p95 = ordered[(95 * len(ordered) + 99) // 100 - 1]
            summary = tuple(value / TICKS_PER_USEC for value in (statistics.median(ordered), p95, ordered[-1]))
            print(f"{name:<28} {format_summary(summary):>26}")

        print(" Tick   Nav us Region   Scan   Dist  State  Slow NPC   AI state  State us")
        slowest = sorted(zip(frames, rows), key=lambda sample: sample[0][detail_start], reverse=True)[:10]
        for frame, row in slowest:
            region, scan, distance, state, slow, npc, state_id = row
            print(f"{frame[0]:5d} {frame[detail_start] / TICKS_PER_USEC:8.0f} "
                  f"{region / TICKS_PER_USEC:6.0f} {scan / TICKS_PER_USEC:6.0f} "
                  f"{distance / TICKS_PER_USEC:6.0f} {state / TICKS_PER_USEC:6.0f} "
                  f"{npc:9d} {state_id:10d} {slow / TICKS_PER_USEC:9.0f}")

    collision_fields = len(frames[0][collision_detail_start:-4])
    has_audio = collision_fields == COLLISION_DETAIL_FIELDS + 5 + FRAME_THREAD_FIELDS + FRAME_AUDIO_FIELDS
    if has_audio:
        collision_fields -= FRAME_AUDIO_FIELDS
    has_threads = collision_fields == COLLISION_DETAIL_FIELDS + 5 + FRAME_THREAD_FIELDS
    if has_threads:
        collision_fields -= FRAME_THREAD_FIELDS
    thread_start = collision_detail_start + collision_fields
    if collision_fields in (COLLISION_DETAIL_FIELDS, COLLISION_DETAIL_FIELDS + 1, COLLISION_DETAIL_FIELDS + 5):
        has_bounds = collision_fields > COLLISION_DETAIL_FIELDS
        has_cpu = collision_fields == COLLISION_DETAIL_FIELDS + 5
        collision_start = audit_start + 10
        samples = []
        cpu_samples = []
        counts = []
        for frame in frames:
            total, pairs, hitboxes = frame[collision_start:collision_start + 3]
            primary, category, overlap, hitbox, response, contacts, *bounds_sample = frame[collision_detail_start:thread_start]
            bounds = bounds_sample[0] if has_bounds else 0
            broad = total - hitbox - response - bounds
            if broad < 0 or not pairs >= primary >= category >= overlap >= hitboxes >= contacts:
                raise ValueError(f"Tick {frame[0]}: collision breakdown is inconsistent")
            samples.append((total, broad, bounds, hitbox, response))
            if has_cpu:
                cpu, bounds_cpu, hitbox_cpu, response_cpu = bounds_sample[1:]
                broad_cpu = cpu - bounds_cpu - hitbox_cpu - response_cpu
                if any(on_cpu > wall for on_cpu, wall in zip(
                    (cpu, broad_cpu, bounds_cpu, hitbox_cpu, response_cpu), samples[-1]
                )) or broad_cpu < 0:
                    raise ValueError(f"Tick {frame[0]}: collision CPU timings are inconsistent")
                cpu_samples.append((cpu, broad_cpu, bounds_cpu, hitbox_cpu, response_cpu, total - cpu))
            counts.append((pairs, primary, category, overlap, hitboxes, contacts))

        print(f"\n{'All-pairs collision (us)':<28} {'Median / p95 / max':>26}")
        labels = ["Total", "Other broad phase" if has_bounds else "Broad phase and traversal",
                  "Bounds checks", "Hitbox selection and test", "Collision response"]
        for index, (label, times) in enumerate(zip(labels, zip(*samples))):
            if index == 2 and not has_bounds:
                continue
            ordered = sorted(times)
            p95 = ordered[(95 * len(ordered) + 99) // 100 - 1]
            summary = tuple(value / TICKS_PER_USEC for value in (statistics.median(ordered), p95, ordered[-1]))
            print(f"{label:<28} {format_summary(summary):>26}")
        print("Median pair counts by stage:")
        for label, values in zip(("Visited", "Primary-cell rule", "Category mask", "Bounds overlap",
                                  "Hitbox tests", "Contacts"), zip(*counts)):
            print(f"  {label:<20} {statistics.median(values):g}")
        bounds_heading = " Bounds us" if has_bounds else ""
        print(f" Tick   Broad us{bounds_heading}  Hitbox us Response us   Pairs Contacts")
        slowest = sorted(zip(frames, samples, counts), key=lambda row: row[1][0], reverse=True)[:5]
        for frame, (_, broad, bounds, hitbox, response), pair_counts in slowest:
            bounds_text = f"{bounds / TICKS_PER_USEC:10.0f}" if has_bounds else ""
            print(f"{frame[0]:5d} {broad / TICKS_PER_USEC:10.0f}{bounds_text} {hitbox / TICKS_PER_USEC:10.0f} "
                  f"{response / TICKS_PER_USEC:11.0f} {pair_counts[0]:7d} {pair_counts[-1]:8d}")

        if has_cpu:
            print(f"\n{'Collision thread 7 time (us)':<28} {'Median / p95 / max':>26}")
            for label, times in zip((*labels, "Time off thread 7"), zip(*cpu_samples)):
                ordered = sorted(times)
                p95 = ordered[(95 * len(ordered) + 99) // 100 - 1]
                summary = tuple(value / TICKS_PER_USEC for value in (statistics.median(ordered), p95, ordered[-1]))
                print(f"{label:<28} {format_summary(summary):>26}")
            print(" Tick Elapsed us Thread 7 us Off-thread us")
            for frame, wall, cpu in sorted(zip(frames, samples, cpu_samples),
                                           key=lambda row: row[1][0], reverse=True)[:5]:
                print(f"{frame[0]:5d} {wall[0] / TICKS_PER_USEC:10.0f} "
                      f"{cpu[0] / TICKS_PER_USEC:11.0f} {cpu[-1] / TICKS_PER_USEC:13.0f}")

    if has_threads:
        print(f"\n{'Frame thread time (us)':<28} {'Median / p95 / max':>26}")
        audio_start = thread_start + FRAME_THREAD_FIELDS
        threads = [frame[thread_start:audio_start] for frame in frames]
        labels = ("T7 frame", "T3 audio", "T4 scheduler", "T6 game", "T9 rumble", "T1 idle", "Other threads")
        for frame, times in zip(frames, threads):
            if sum(times) != frame[1]:
                raise ValueError(f"Tick {frame[0]}: frame thread times do not add up")
        for label, times in zip(labels, zip(*threads)):
            ordered = sorted(times)
            p95 = ordered[(95 * len(ordered) + 99) // 100 - 1]
            summary = tuple(value / TICKS_PER_USEC for value in (statistics.median(ordered), p95, ordered[-1]))
            print(f"{label:<28} {format_summary(summary):>26}")
        print(" Tick Elapsed us    T7    T3    T4    T6    T9  Idle Other")
        for frame, times in sorted(zip(frames, threads), key=lambda row: row[0][1], reverse=True)[:10]:
            buckets = " ".join(f"{value / TICKS_PER_USEC:5.0f}" for value in times)
            print(f"{frame[0]:5d} {frame[1] / TICKS_PER_USEC:10.0f} {buckets}")

    if has_audio:
        audio_rows = []
        for frame, times in zip(frames, threads):
            synth, dma, builds, tasks, lookups, transfers = frame[audio_start:-4]
            other = times[1] - synth - dma
            if other < 0:
                raise ValueError(f"Tick {frame[0]}: audio CPU time exceeds thread 3 time")
            audio_rows.append((synth, dma, other, builds, tasks, lookups, transfers))
        print(f"\n{'Audio thread time (us)':<28} {'Median / p95 / max':>26}")
        for label, times in zip(("alAudioFrame excluding DMA", "Sample DMA CPU work", "Other audio work"),
                                zip(*audio_rows)):
            ordered = sorted(times)
            p95 = ordered[(95 * len(ordered) + 99) // 100 - 1]
            summary = tuple(value / TICKS_PER_USEC for value in (statistics.median(ordered), p95, ordered[-1]))
            print(f"{label:<28} {format_summary(summary):>26}")
        print(" Tick   Frame us Synth us DMA us Other us Builds Tasks Lookups Transfers")
        ranked = sorted(zip(frames, audio_rows), key=lambda row: row[0][1], reverse=True)
        for frame, (synth, dma, other, builds, tasks, lookups, transfers) in ranked[:10]:
            print(f"{frame[0]:5d} {frame[1] / TICKS_PER_USEC:10.0f} "
                  f"{synth / TICKS_PER_USEC:8.0f} {dma / TICKS_PER_USEC:6.0f} "
                  f"{other / TICKS_PER_USEC:8.0f} {builds:6d} {tasks:5d} {lookups:7d} {transfers:9d}")

    if species_path:
        header = Path(__file__).resolve().parents[1] / "include/animals.h"
        definitions = header.read_text().split("// classes", 1)[0]
        names = {int(value): name for name, value in
                 re.findall(r"^#define[ 	]+(\w+)[ 	]+(\d+)\b", definitions, re.MULTILINE)}
        rows = [(kind, cycles, calls, matrices) for kind, (cycles, calls, matrices)
                in enumerate(SPECIES_RECORD.iter_unpack(species_path.read_bytes())) if calls]
        print(f"\n{'Species':<24} {'us/tick':>8} {'us/call':>8} {'Calls':>7} {'Matrix':>7}")
        for kind, cycles, calls, matrices in sorted(rows, key=lambda row: row[1], reverse=True):
            usec = cycles / TICKS_PER_USEC
            print(f"{names.get(kind, str(kind)):<24} {usec / len(frames):8.1f} {usec / calls:8.1f} "
                  f"{calls:7d} {matrices:7d}")


def print_audio_builds(path, legacy=False):
    raw = path.read_bytes()
    record = LEGACY_AUDIO_BUILD_RECORD if legacy else AUDIO_BUILD_RECORD
    if not raw or len(raw) % record.size:
        raise ValueError(f"Audio capture must contain complete {record.size}-byte build records")
    rows = list(record.iter_unpack(raw))
    print(f"\nalAudioFrame builds: {len(rows)}")
    timings = [
        ("Elapsed", [row[1] for row in rows]),
        ("Thread 3 CPU", [row[2] for row in rows]),
        ("Output pull CPU excluding DMA", [row[3] for row in rows]),
        ("Sample DMA CPU", [row[4] for row in rows]),
        ("Remaining CPU (players and bookkeeping)", [row[2] - row[3] - row[4] for row in rows]),
    ]
    if not legacy and any(row[13] or row[14] for row in rows):
        timings[3:3] = [
            ("  Voice pull CPU excluding DMA", [row[11] for row in rows]),
            ("  Effects CPU excluding aux bus", [row[12] for row in rows]),
            ("  Bus/output and profiler overhead", [row[3] - row[11] - row[12] for row in rows]),
        ]
        print(f"Voice pulls: {sum(row[13] for row in rows)}, effects pulls: {sum(row[14] for row in rows)}")
    for label, values in timings:
        ordered = sorted(values)
        p95 = ordered[(95 * len(ordered) - 1) // 100]
        summary = tuple(value / TICKS_PER_USEC for value in (statistics.median(ordered), p95, ordered[-1]))
        print(f"{label:<42} {format_summary(summary)} us (median / p95 / max)")

    print("\nSlowest builds by thread 3 CPU")
    print("Build  Saved ticks     CPU us  Chunks  Samples  Commands  Alloc voices  DMA lookups  Transfers")
    for index, row in sorted(enumerate(rows, 1), key=lambda item: item[1][2], reverse=True)[:10]:
        ticks, _, cpu, _, _, chunks, samples, commands, voices, lookups, transfers = row[:11]
        print(f"{index:5d} {ticks:12d} {cpu / TICKS_PER_USEC:10.0f} {chunks:7d} {samples:8d} "
              f"{commands:9d} {voices:13d} {lookups:12d} {transfers:10d}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path, nargs="?")
    parser.add_argument("comparison", type=Path, nargs="?")
    parser.add_argument("--species", type=Path)
    parser.add_argument("--audio-builds", type=Path)
    parser.add_argument("--legacy-audio-builds", action="store_true", help="read 44-byte audio records")
    args = parser.parse_args()

    if args.audio_builds:
        try:
            print_audio_builds(args.audio_builds, args.legacy_audio_builds)
        except (OSError, ValueError) as error:
            parser.error(str(error))
        if not args.capture:
            return
    if not args.capture:
        parser.error("supply a frame capture or --audio-builds")

    try:
        phases, frames = load_capture(args.capture)
        steady_start = int(frames[0][0] == 1)
        stats = summaries(phases, frames[steady_start:])
        if args.comparison:
            other_phases, comparison = load_capture(args.comparison)
            if phases != other_phases or [frame[0] for frame in frames] != [frame[0] for frame in comparison]:
                raise ValueError("Captures must use the same phases and cover the same input ticks")
            comparison_stats = summaries(phases, comparison[steady_start:])
    except ValueError as error:
        parser.error(str(error))

    labels = ("Frame build", *phases)
    if phases == LEGACY_PHASES:
        labels += ("Other frame work",)

    if args.comparison:
        for label, index in (("main commands", -4), ("layer commands", -3), ("recorded input", -2), ("player X/Z", -1)):
            mismatch = [left[0] for left, right in zip(frames, comparison) if left[index] != right[index]]
            if mismatch:
                print(f"{label}: differs on {len(mismatch)} ticks, starting at {mismatch[0]}")
            else:
                print(f"{label}: matches on every tick")

    if steady_start:
        message = f"Startup tick: {frames[0][1] / TICKS_PER_USEC / 1000:.1f} ms"
        if args.comparison:
            message += f" / {comparison[0][1] / TICKS_PER_USEC / 1000:.1f} ms"
        print(message)
    print(f"Timing summary covers ticks {frames[steady_start][0]}–{frames[-1][0]}")

    if args.comparison:
        print(f"{'Phase (us)':<28} {'First median / p95 / max':>26} {'Second median / p95 / max':>26} {'Median delta':>13}")
        for label, left, right in zip(labels, stats, comparison_stats):
            delta = f"{(right[0] / left[0] - 1):+.1%}" if left[0] else "n/a"
            print(f"{label:<28} {format_summary(left):>26} {format_summary(right):>26} {delta:>13}")
    else:
        print(f"{'Phase (us)':<28} {'Median / p95 / max':>26}")
        order = [0] + sorted(range(1, len(labels)), key=lambda index: stats[index][0], reverse=True)
        for index in order:
            print(f"{labels[index]:<28} {format_summary(stats[index]):>26}")
        try:
            print_animals(frames[steady_start:], args.species)
        except (ValueError, struct.error) as error:
            parser.error(str(error))


if __name__ == "__main__":
    main()
