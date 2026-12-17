# Greedily picks the statistic with the largest expected time improvement over NONE, ignoring size; every
# column gets at most one statistic. The improvement of a statistic on a column only counts the row groups and
# queries that the statistics already picked for the row group's other columns do not prune (see time_model.py).
# Usage: greedy_simple.py <final.csv> <assignment_out.csv> <budget> <timing.json> [coverage.csv]
import heapq
import itertools
import sys

from time_model import NONE_STATISTIC, load_row_groups, write_assignment

row_groups = load_row_groups(sys.argv[1], sys.argv[4], sys.argv[5] if len(sys.argv) > 5 else None)
budget = int(sys.argv[3])

for row_group in row_groups.values():
    for statistics in row_group.options.values():
        budget -= statistics[NONE_STATISTIC][0]

# As in greedy.py, the heap is kept exact: when a column gets a statistic, the options on the row group's
# other columns that prune some of the same elements are recomputed and pushed with a new version.
version = {}
counter = itertools.count()


def entry(key, col, statistic, others):
    option = (key, col, statistic)
    version[option] = version.get(option, 0) + 1
    if statistic == NONE_STATISTIC or row_groups[key].assigned[col] != NONE_STATISTIC:
        return None
    gain, extra_size = row_groups[key].gain(col, statistic, others)
    if gain <= 0:
        return None
    return ((-gain, extra_size), next(counter), version[option], option)


pq = []
for key, row_group in row_groups.items():
    for col, statistics in row_group.options.items():
        others = row_group.covered_by_others(col)
        for statistic in statistics:
            new_entry = entry(key, col, statistic, others)
            if new_entry:
                pq.append(new_entry)
heapq.heapify(pq)

while pq:
    (_, extra_size), _, entry_version, option = heapq.heappop(pq)
    if entry_version != version[option]:
        continue
    key, col, statistic = option
    row_group = row_groups[key]
    if row_group.assigned[col] != NONE_STATISTIC or extra_size > budget:
        continue  # the column already has its statistic, or the option does not fit (the budget only shrinks)
    budget -= extra_size
    changed = row_group.options[col][NONE_STATISTIC][2] ^ row_group.options[col][statistic][2]
    row_group.assigned[col] = statistic

    for other_col, statistics in row_group.options.items():
        if other_col == col or row_group.assigned[other_col] != NONE_STATISTIC:
            continue
        if statistics[NONE_STATISTIC][2] & changed:
            affected = list(statistics)
        else:
            affected = [s for s, (_, _, mask) in statistics.items() if mask & changed]
        if affected:
            others = row_group.covered_by_others(other_col)
            for other_statistic in affected:
                new_entry = entry(key, other_col, other_statistic, others)
                if new_entry:
                    heapq.heappush(pq, new_entry)

write_assignment(sys.argv[2], row_groups)
