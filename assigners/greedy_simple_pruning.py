"""Simple greedy assigner with the old cost function: raw pruning power.

This is greedy_simple.py as it was before the time-based cost model (774f41c3^), kept to
compare the two cost functions. Options are taken in order of decreasing pruning power
(ties: smaller first), at most one statistic per partition, while they fit the budget.

Usage: greedy_simple_pruning.py final.csv assignment.csv budget
"""
import csv
import sys

from time_model import NONE_STATISTIC, write_assignment

in_path, out_path, budget = sys.argv[1], sys.argv[2], int(sys.argv[3])

mapping = {}
options = []

with open(in_path, newline="") as f:
    for row in csv.DictReader(f):
        key = (row["table_name"], int(row["rowgroup"]), int(row["col"]))
        statistic, size = int(row["statistic"]), int(row["size"])
        if statistic == NONE_STATISTIC:
            budget -= size
            mapping[key] = statistic
        else:
            options.append((-float(row["pruning_power"]), size, *key, statistic))

options.sort()

for _, size, table_name, rowgroup, col, statistic in options:
    key = (table_name, rowgroup, col)
    if mapping[key] == NONE_STATISTIC and size <= budget:
        budget -= size
        mapping[key] = statistic

write_assignment(out_path, mapping)
