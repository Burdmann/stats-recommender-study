# Greedily picks the statistic with the largest expected time improvement over NONE, ignoring size.
# Usage: greedy_simple.py <final.csv> <assignment_out.csv> <budget> <timing.json>
import sys

from time_model import NONE_STATISTIC, load_options, write_assignment

options = load_options(sys.argv[1], sys.argv[4])
budget = int(sys.argv[3])

mapping = {}
candidates = []
for key, stats in options.items():
    none_size, none_benefit = stats[NONE_STATISTIC]
    budget -= none_size
    mapping[key] = NONE_STATISTIC
    for statistic, (size, benefit) in stats.items():
        improvement = benefit - none_benefit
        if statistic != NONE_STATISTIC and improvement > 0:
            candidates.append((-improvement, size - none_size, key, statistic))

candidates.sort()

for _, extra_size, key, statistic in candidates:
    if mapping[key] == NONE_STATISTIC and extra_size <= budget:
        budget -= extra_size
        mapping[key] = statistic

write_assignment(sys.argv[2], mapping)
