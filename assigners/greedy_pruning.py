"""Greedy assigner with the old cost function: pruning power per byte.

This is greedy.py as it was before the time-based cost model (774f41c3^), kept to compare
the two cost functions. Statistics are ranked by the extra pruning power they add to a
partition per extra byte over the statistic currently assigned there.

Usage: greedy_pruning.py final.csv assignment.csv budget
"""
import csv
import heapq
import sys
from collections import defaultdict

from time_model import NONE_STATISTIC, write_assignment

in_path, out_path, budget = sys.argv[1], sys.argv[2], int(sys.argv[3])

mapping = {}
current_pruning_power = defaultdict(float)
current_size = defaultdict(int)
pq = []

with open(in_path, newline="") as f:
    for row in csv.DictReader(f):
        key = (row["table_name"], int(row["rowgroup"]), int(row["col"]))
        statistic, size = int(row["statistic"]), int(row["size"])
        pruning_power = float(row["pruning_power"])
        if statistic == NONE_STATISTIC:
            budget -= size
            mapping[key] = statistic
            current_size[key] = size
        else:
            pq.append((-pruning_power / size, pruning_power, *key, statistic, size))

heapq.heapify(pq)

while pq:
    val, pruning_power, table_name, rowgroup, col, statistic, size = heapq.heappop(pq)
    key = (table_name, rowgroup, col)
    if size - current_size[key] > budget or pruning_power <= current_pruning_power[key]:
        continue
    new_val = -(pruning_power - current_pruning_power[key]) / (size - current_size[key])
    if val != new_val:
        heapq.heappush(pq, (new_val, pruning_power, table_name, rowgroup, col, statistic, size))
        continue
    budget -= size - current_size[key]
    mapping[key] = statistic
    current_pruning_power[key] = pruning_power
    current_size[key] = size

write_assignment(out_path, mapping)
