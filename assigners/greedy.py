# Greedily picks the statistic upgrade with the largest expected time improvement per byte.
# The improvement of a statistic on a column only counts the row groups and queries that the statistics on
# the row group's other columns do not already prune (see time_model.py).
# Usage: greedy.py <final.csv> <assignment_out.csv> <budget> <timing.json> [coverage.csv]
import sys

from time_model import greedy, load_row_groups, write_assignment

row_groups = load_row_groups(sys.argv[1], sys.argv[4], sys.argv[5] if len(sys.argv) > 5 else None)
write_assignment(sys.argv[2], greedy(row_groups, int(sys.argv[3])))
