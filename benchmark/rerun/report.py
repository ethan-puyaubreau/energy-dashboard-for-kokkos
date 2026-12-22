"""Print the tables of fences.sh and muelu.sh.

    report.py fences DIR    time and energy added by the connector, report against counter
    report.py muelu DIR     time and energy per system, AMG against CG
    report.py self-check    check the integration and the driver output parser

Each cell is the median of the runs, then the lowest and highest. Ratios are paired by round.
"""

import csv
import re
import sys
from bisect import bisect_left, bisect_right
from pathlib import Path
from statistics import mean, median

SETUP, SOLVE = "Driver: 2 - MueLu Setup", "Driver: 5 - Belos Solve"
SYSTEMS, SKIPPED = 40, 5
COUNTER_WAIT_NS = 300_000_000  # fence_cost waits this long after a block to read the counter


def spread(values, digits):
    # Adding 0.0 turns -0.0 into 0.0
    mid, low, high = (round(f(values), digits) + 0.0 for f in (median, min, max))
    return f"{mid:.{digits}f} ({low:.{digits}f} to {high:.{digits}f})"


def read_csv(path):
    with open(path, newline="", encoding="utf-8") as file:
        return list(csv.DictReader(file))


def energy(samples, start, end):
    """Joules between two times in ns: trapezoids, with linear interpolation at both ends."""
    times = [t for t, _ in samples]

    def power(t):
        i = bisect_left(times, t)
        if i == 0 or i == len(times):
            return samples[min(i, len(times) - 1)][1]
        (t0, p0), (t1, p1) = samples[i - 1], samples[i]
        return p0 + (p1 - p0) * (t - t0) / (t1 - t0)

    inside = samples[bisect_right(times, start):bisect_left(times, end)]
    points = [(start, power(start)), *inside, (end, power(end))]
    return sum((p0 + p1) / 2 * (t1 - t0) for (t0, p0), (t1, p1) in zip(points, points[1:])) / 1e9


def read_trace(run, setting):
    """Return the power samples and the events, sorted by start. An MPI run adds rank_0/.
    `setting` is text that metadata.json must hold, to prove the mode of the connector."""
    found = list((run / "trace").glob("**/power_samples.csv"))
    if len(found) != 1:
        sys.exit(f"{run}: {len(found)} traces instead of one")
    if setting not in (found[0].parent / "metadata.json").read_text(encoding="utf-8"):
        sys.exit(f"{run}: metadata.json does not have {setting}")
    samples = [(int(r["timestamp_ns"]), float(r["power_watts"])) for r in read_csv(found[0])]
    if not samples:
        sys.exit(f"{run}: no power sample")
    events = read_csv(found[0].parent / "events.csv")
    return samples, sorted((int(e["start_ns"]), int(e["end_ns"]), e["name"]) for e in events)


def fences_table(root):
    modes = ("none", "kernels", "regions")
    rounds = sorted(int(d.name[8:]) for d in root.glob("none_rep*"))
    rounds = [r for r in rounds if all((root / f"{m}_rep{r}/CLEAN").exists() for m in modes)]
    if not rounds:
        sys.exit(f"No complete round in {root}")
    blocks, errors = {}, {}
    for r in rounds:
        for mode in modes:
            run = root / f"{mode}_rep{r}"
            blocks[mode, r] = {row["block"]: row for row in read_csv(run / "blocks.csv")}
            if mode == "none":
                continue
            samples, events = read_trace(run, '"fences": "regions"' if mode == "regions" else "")
            spans = {name: (start, end) for start, end, name in events}
            for name, row in blocks[mode, r].items():
                start, end = spans[f"block_{name}"]
                joules, counter = energy(samples, start, end + COUNTER_WAIT_NS), float(row["counter_j"])
                # The counter of some GPUs stops while instant power is read.
                errors[mode, r, name] = 100 * (joules / counter - 1) if counter > 0 else float("nan")

    def added(mode, name, field):
        value = lambda m, r: float(blocks[m, r][name][field])
        return spread([100 * (value(mode, r) / value("none", r) - 1) for r in rounds], 1)

    print(f"{len(rounds)} rounds\n")
    print("| Block | Kernels | Fences | Added time (%) | Added energy (%) | Trace against counter (%) |")
    print("| :--- | ---: | :--- | ---: | ---: | ---: |")
    for name, row in blocks["none", rounds[0]].items():
        for mode in modes[1:]:
            print("|", " | ".join((name, row["kernels"], mode, added(mode, name, "seconds"),
                                   added(mode, name, "counter_j"),
                                   spread([errors[mode, r, name] for r in rounds], 1))), "|")
    print("\nTime of one kernel without the connector:")
    for name, row in blocks["none", rounds[0]].items():
        if int(row["kernels"]):
            seconds = median(float(blocks["none", r][name]["seconds"]) for r in rounds)
            print(f"  {name}: {1e6 * seconds / int(row['kernels']):.1f} us")


def driver_ms(text):
    """Milliseconds per system from the timers of the driver: mean setup, plus mean solve."""
    setups = [float(s) for s in re.findall(r"^MueLu setup time.*?\s([\d.]+) \(1\)", text, re.M)]
    solve = re.search(r"Driver: 5 - Belos Solve: ([\d.e+-]+).*?\[(\d+)\]", text)
    if not solve or len(setups) not in (0, SYSTEMS):
        sys.exit(f"Driver output not understood: {len(setups)} setups")
    return 1e3 * ((mean(setups[SKIPPED:]) if setups else 0) + float(solve[1]) / int(solve[2]))


def muelu_run(run, solver, mode):
    """Return (driver ms, trace ms, J) per system. Without the connector, the last two are None."""
    ms = driver_ms((run / "out.txt").read_text(encoding="utf-8", errors="replace"))
    if mode == "none":
        return ms, None, None
    samples, events = read_trace(run, '"region_depth": 2' if mode == "depth2" else "")
    events = [e for e in events if e[2] in (SETUP, SOLVE)]
    names = [SETUP, SOLVE] if solver == "amg" else [SOLVE]
    if [e[2] for e in events] != names * SYSTEMS:
        sys.exit(f"{run}: the trace does not hold {SYSTEMS} systems")
    start, end = events[SKIPPED * len(names)][0], events[-1][1]
    systems = SYSTEMS - SKIPPED
    return ms, (end - start) / 1e6 / systems, energy(samples, start, end) / systems


def muelu_table(root):
    runs = {}
    for clean in root.glob("n*/*/CLEAN"):
        solver, mode, r = clean.parent.name.split("-")
        runs[int(clean.parent.parent.name[1:]), mode, int(r[1:]), solver] = muelu_run(clean.parent, solver, mode)
    if not runs:
        sys.exit(f"No clean run in {root}")

    def pairs(n, mode, field):
        rounds = sorted(k[2] for k in runs if k[:2] == (n, mode) and k[3] == "amg")
        found = [(runs[n, mode, r, "amg"][field], runs[n, mode, r, "cg"][field])
                 for r in rounds if (n, mode, r, "cg") in runs]
        return [] if any(a is None for a, _ in found) else found

    cases = sorted({k[:2] for k in runs})
    print("| N | Connector | Source | Rounds | AMG | CG | AMG / CG |")
    print("| ---: | :--- | :--- | ---: | ---: | ---: | ---: |")
    for n, mode in cases:
        for field, source in enumerate(("Driver timers, ms", "Trace, ms", "Trace, J")):
            found = pairs(n, mode, field)
            if found:
                amg, cg = zip(*found)
                print("|", " | ".join((str(n), mode, source, str(len(found)), spread(amg, 2),
                                       spread(cg, 2), spread([a / c for a, c in found], 3))), "|")
    print("\nTime added by the connector (%), from the driver timers:")
    for n, mode in cases:
        for solver in ("amg", "cg"):
            added = [100 * (v[0] / runs[n, "none", r, solver][0] - 1)
                     for (n_, m, r, s), v in runs.items()
                     if (n_, m, s) == (n, mode, solver) and (n, "none", r, solver) in runs]
            if mode != "none" and added:
                print(f"  N = {n}, {solver}, {mode}: {spread(added, 1)}")


def self_check():
    second = 10**9
    ramp = [(i * second, 100.0 * i) for i in range(5)]
    assert energy(ramp, second, 3 * second) == 400
    assert energy(ramp, second // 2, second * 3 // 2) == 100  # both ends between samples
    assert energy(ramp, second // 4, second // 2) == 9.375  # no sample inside
    assert energy(ramp, 4 * second, 6 * second) == 800  # after the last sample
    text = "".join(f"MueLu setup time (Laplace3D)    {t} (1)\n" for t in [9.0] * 5 + [0.2] * 35)
    text += "|   Driver: 5 - Belos Solve: 2.0 - 13.9794% [40]\n"
    assert round(driver_ms(text), 6) == 250
    print("ok")


if __name__ == "__main__":
    command = sys.argv[1:2]
    if command == ["self-check"]:
        self_check()
    elif command == ["fences"] and len(sys.argv) == 3:
        fences_table(Path(sys.argv[2]))
    elif command == ["muelu"] and len(sys.argv) == 3:
        muelu_table(Path(sys.argv[2]))
    else:
        sys.exit(__doc__)
