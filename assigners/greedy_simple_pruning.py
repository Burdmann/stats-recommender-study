"""Simple greedy assigner with the old cost function: raw pruning power.

This is greedy_simple.py as it was before the time-based cost model (774f41c3^), kept to
compare the two cost functions. Options are taken in order of decreasing pruning power
(ties: smaller first), at most one statistic per partition, while they fit the budget.

Usage: greedy_simple_pruning.py final.csv assignment.csv budget
"""
import csv
import sys

from time_model import NONE_STATISTIC, is_multi_column, slot, write_assignment

in_path, out_path, budget = sys.argv[1], sys.argv[2], int(sys.argv[3])

mapping = {}
options = []

with open(in_path, newline="") as f:
    for row in csv.DictReader(f):
        key = (row["table_name"], int(row["rowgroup"]), slot(row["col"]))
        statistic, size = int(row["statistic"]), int(row["size"])
        if statistic == NONE_STATISTIC:
            budget -= size
            mapping[key] = statistic
        else:
            # a pair slot ("3;7") has no NONE row: not having a pair statistic costs nothing (see time_model.py)
            if is_multi_column(key[2]):
                mapping.setdefault(key, NONE_STATISTIC)
            # ties are broken by table, row group, then column: single columns in order, then the pair slots
            # (ints and "3;7" strings do not compare, so the column is ordered by a tuple)
            col_order = (is_multi_column(key[2]), tuple(map(int, str(key[2]).split(";"))))
            options.append((-float(row["pruning_power"]), size, key[0], key[1], col_order, key[2], statistic))

options.sort()

for _, size, table_name, rowgroup, _, col, statistic in options:
    key = (table_name, rowgroup, col)
    if mapping[key] == NONE_STATISTIC and size <= budget:
        budget -= size
        mapping[key] = statistic

# without a line there is no pair statistic, so pair slots left at NONE get none
write_assignment(out_path, {key: statistic for key, statistic in mapping.items()
                            if not (is_multi_column(key[2]) and statistic == NONE_STATISTIC)})
