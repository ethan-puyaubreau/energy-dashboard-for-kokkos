"""Compare the hot and cold phases of duration_sweep with each workload running alone.

One run, from a trace directory and the saved output of `analyze` on it:
    sweep_report.py TRACE_DIR REPORT --gpu NAME --run N --csv FILE
Appends one line per duration and workload to FILE, and prints the separation, the drift
of the references and the median time between two changed power readings.

All runs, as the Markdown table of the README:
    sweep_report.py --summarize FILE
"""

import argparse
import csv
import re
import sys
from collections import defaultdict
from pathlib import Path
from statistics import mean, median

FIELDS = (
    "gpu,run,duration_ms,kernel,calls,measured_s,attributed_j,phase_ms,"
    "attributed_w,reference_w,error_percent,separation"
).split(",")
KERNELS = ("hot", "cold")


def read_regions(report):
    """Return {region name: (calls, seconds, joules)} from a saved terminal table."""
    regions = {}
    for line in Path(report).read_text(encoding="utf-8").splitlines():
        cells = [cell.strip() for cell in re.split("[│┆]", line)[1:-1]]
        if len(cells) == 8 and cells[1] == "USER_REGION":
            regions[cells[0]] = (int(cells[2]), float(cells[3]), float(cells[4]))
    return regions


def watts(regions, name):
    if name not in regions:
        sys.exit(f"Region {name} is missing from the report")
    _, seconds, joules = regions[name]
    if seconds <= 0:
        sys.exit(f"Region {name} is too short for the 1 ms rounding of the report")
    return joules / seconds


def median_change_ms(trace_dir):
    """Median time between two changed readings, per device."""
    changes = defaultdict(list)
    last = {}
    with open(Path(trace_dir) / "power_samples.csv", newline="", encoding="utf-8") as file:
        for row in csv.DictReader(file):
            device = f"{row['domain']} {row['device_id']}"
            if last.get(device) != row["power_watts"]:
                changes[device].append(int(row["timestamp_ns"]))
                last[device] = row["power_watts"]
    return {
        device: median(b - a for a, b in zip(times, times[1:])) / 1e6 if len(times) > 1 else None
        for device, times in changes.items()
    }


def report_run(args):
    regions = read_regions(args.report)
    solo = {k: [watts(regions, f"{k}_solo_{when}") for when in ("before", "after")] for k in KERNELS}
    reference = {k: mean(solo[k]) for k in KERNELS}
    contrast = reference["hot"] - reference["cold"]

    names = [re.fullmatch(r"(?:hot|cold)_(\d+)ms", name) for name in regions]
    durations = sorted({int(match[1]) for match in names if match})
    if not durations:
        sys.exit("No hot_<D>ms or cold_<D>ms region in the report")

    rows = []
    for d in durations:
        power = {k: watts(regions, f"{k}_{d}ms") for k in KERNELS}
        separation = (power["hot"] - power["cold"]) / contrast if abs(contrast) >= 1 else None
        print(f"{d:>6} ms: separation", "undefined" if separation is None else f"{separation:.3f}")
        for k in KERNELS:
            calls, seconds, joules = regions[f"{k}_{d}ms"]
            rows.append(
                {
                    "gpu": args.gpu,
                    "run": args.run,
                    "duration_ms": d,
                    "kernel": k,
                    "calls": calls,
                    "measured_s": seconds,
                    "attributed_j": joules,
                    "phase_ms": f"{1000 * seconds / calls:.3f}",
                    "attributed_w": f"{power[k]:.2f}",
                    "reference_w": f"{reference[k]:.2f}",
                    "error_percent": f"{100 * (power[k] - reference[k]) / reference[k]:.2f}",
                    "separation": "" if separation is None else f"{separation:.4f}",
                }
            )

    for k in KERNELS:
        before, after = solo[k]
        drift = 100 * (after - before) / before
        print(f"{k} reference: {before:.1f} W before, {after:.1f} W after, drift {drift:+.1f}%")
    changes = median_change_ms(args.trace_dir)
    for device, ms in changes.items():
        print(f"{device}:", "the reading never changes" if ms is None
              else f"the reading changes every {ms:.1f} ms (median)")
    if len(changes) > 1:
        print("Warning: the report adds the power of every device above.", file=sys.stderr)

    with open(args.csv, "a", newline="", encoding="utf-8") as file:
        writer = csv.DictWriter(file, FIELDS, lineterminator="\n")
        if file.tell() == 0:
            writer.writeheader()
        writer.writerows(rows)


def spread(values, digits):
    if any(value == "" for value in values):
        return "undefined"
    numbers = [float(value) for value in values]
    # Adding 0.0 turns -0.0 into 0.0
    mid, low, high = (round(f(numbers), digits) + 0.0 for f in (median, min, max))
    return f"{mid:.{digits}f} ({low:.{digits}f} to {high:.{digits}f})"


def summarize(path):
    groups = defaultdict(lambda: defaultdict(list))
    with open(path, newline="", encoding="utf-8") as file:
        for row in csv.DictReader(file):
            groups[row["gpu"], int(row["duration_ms"])][row["kernel"]].append(row)

    print("| GPU | Phase length D | Runs | Separation | Hot error (%) | Cold error (%) |")
    print("| :--- | ---: | ---: | ---: | ---: | ---: |")
    for (gpu, d), kernels in sorted(groups.items()):
        hot, cold = kernels["hot"], kernels["cold"]
        cells = [
            gpu,
            f"{d} ms",
            str(len(hot)),
            spread([row["separation"] for row in hot], 2),
            spread([row["error_percent"] for row in hot], 1),
            spread([row["error_percent"] for row in cold], 1),
        ]
        print("|", " | ".join(cells), "|")


def main():
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    parser.add_argument("trace_dir", nargs="?")
    parser.add_argument("report", nargs="?")
    parser.add_argument("--gpu")
    parser.add_argument("--run", type=int)
    parser.add_argument("--csv")
    parser.add_argument("--summarize", metavar="FILE")
    args = parser.parse_args()
    if args.summarize:
        summarize(args.summarize)
    elif None in (args.trace_dir, args.report, args.gpu, args.run, args.csv):
        parser.error("TRACE_DIR, REPORT, --gpu, --run and --csv are required")
    else:
        report_run(args)


if __name__ == "__main__":
    main()
