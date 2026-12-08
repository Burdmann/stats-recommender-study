"""Expected query-time model shared by the greedy assigners.

The expected time a statistic s contributes on one (table, rowgroup, col) partition is

    benefit(s) = pruning_power(s) * avg_time_saved_per_pruned_partition
               - num_evaluations(s) * avg_eval_time(s)

i.e. the scan time saved by the partitions it prunes, minus the time spent evaluating it.
The improvement of s over another statistic on the same partition is the difference of
their benefits. All times are in nanoseconds.

Inputs are the final.csv and timing.json produced by analyser_processor.py.
"""
import csv
import json
import sys
from collections import defaultdict

NONE_STATISTIC = 0


def load_options(final_csv, timing_json):
    """Returns {(table_name, rowgroup, col): {statistic: (size, benefit_ns)}}."""
    with open(timing_json) as f:
        timing = json.load(f)
    time_saved_per_pruned = timing["avg_time_saved_per_pruned_partition_ns"]
    if time_saved_per_pruned is None:
        sys.exit(f"{timing_json} has no scan time measurements (no partition was scanned)")
    eval_time = {s["statistic"]: s["avg_eval_time_ns"] or 0.0 for s in timing["statistics"]}

    options = defaultdict(dict)
    with open(final_csv, newline="") as f:
        reader = csv.DictReader(f)
        if "num_evaluations" not in reader.fieldnames:
            sys.exit(f"{final_csv} has no num_evaluations column; regenerate it with analyser_processor.py")
        for row in reader:
            key = (row["table_name"], int(row["rowgroup"]), int(row["col"]))
            statistic = int(row["statistic"])
            benefit = (int(row["pruning_power"]) * time_saved_per_pruned
                       - int(row["num_evaluations"]) * eval_time[statistic])
            options[key][statistic] = (int(row["size"]), benefit)

    for key, stats in options.items():
        if NONE_STATISTIC not in stats:
            sys.exit(f"partition {key} has no NONE ({NONE_STATISTIC}) statistic in {final_csv}")
    return options


def write_assignment(out_path, mapping):
    with open(out_path, "w+") as out:
        out.write("table_name,rowgroup,col,statistic\n")
        for (table_name, rowgroup, col), statistic in mapping.items():
            out.write(f"{table_name},{rowgroup},{col},{statistic}\n")
