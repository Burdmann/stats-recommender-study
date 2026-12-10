"""Expected query-time model shared by the greedy assigners.

The expected time a statistic s contributes on one (table, rowgroup, col) partition is

    benefit(s) = time_saved(s) - num_evaluations(s) * avg_eval_time(s)

i.e. the scan time saved by the partitions it prunes, minus the time spent evaluating it.
time_saved(s) sums, over every query in which s pruned the partition, that query's measured
scan time per scanned partition (the time_saved_ns column), so pruning for an expensive query
is worth more than pruning for a cheap one.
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
    eval_time = {s["statistic"]: s["avg_eval_time_ns"] or 0.0 for s in timing["statistics"]}

    options = defaultdict(dict)
    with open(final_csv, newline="") as f:
        reader = csv.DictReader(f)
        for column in ("num_evaluations", "time_saved_ns"):
            if column not in reader.fieldnames:
                sys.exit(f"{final_csv} has no {column} column; regenerate it with analyser_processor.py")
        for row in reader:
            key = (row["table_name"], int(row["rowgroup"]), int(row["col"]))
            statistic = int(row["statistic"])
            benefit = float(row["time_saved_ns"]) - int(row["num_evaluations"]) * eval_time[statistic]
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
