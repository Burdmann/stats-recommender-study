# Greedily picks the statistic upgrade with the largest expected time improvement per byte.
# Usage: greedy.py <final.csv> <assignment_out.csv> <budget> <timing.json>
import sys
import heapq

from time_model import NONE_STATISTIC, load_options, write_assignment

options = load_options(sys.argv[1], sys.argv[4])
budget = int(sys.argv[3])

# Every partition starts with the NONE statistic, which has to fit in the budget.
mapping = {}
current_benefit = {}
current_size = {}
for key, stats in options.items():
    size, benefit = stats[NONE_STATISTIC]
    budget -= size
    mapping[key] = NONE_STATISTIC
    current_benefit[key] = benefit
    current_size[key] = size


def priority(gain, extra_size):
    """Heap priority of an upgrade (smaller pops first), or None if it does not improve time."""
    if gain <= 0:
        return None
    if extra_size <= 0:  # faster and not larger: take it before anything that costs bytes
        return (float("-inf"), -gain)
    return (-gain / extra_size, -gain)


pq = []
for key, stats in options.items():
    for statistic, (size, benefit) in stats.items():
        prio = priority(benefit - current_benefit[key], size - current_size[key])
        if prio is not None:
            pq.append((prio, key, statistic))
heapq.heapify(pq)

# Lazy greedy: an entry's priority is recomputed against the partition's current statistic
# when popped, and re-queued if it went stale.
while pq:
    prio, key, statistic = heapq.heappop(pq)
    size, benefit = options[key][statistic]
    gain = benefit - current_benefit[key]
    extra_size = size - current_size[key]
    new_prio = priority(gain, extra_size)
    if new_prio is None or extra_size > budget:
        continue
    if new_prio != prio:
        heapq.heappush(pq, (new_prio, key, statistic))
        continue
    budget -= extra_size
    mapping[key] = statistic
    current_benefit[key] = benefit
    current_size[key] = size

write_assignment(sys.argv[2], mapping)
