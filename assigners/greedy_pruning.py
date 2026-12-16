"""Greedy assigner with the pruning-power cost function, per byte.

Like greedy.py, but a statistic is worth the number of (command, row group) pairs it prunes that the row
group's other columns do not already prune, ignoring scan and evaluation time; this is the cost function the
greedy assigners used before the time-based model (774f41c3^), without counting a row group twice when
several columns of a query prune it.

Usage: greedy_pruning.py final.csv assignment.csv budget [coverage.csv]
"""
import sys

from time_model import greedy, load_row_groups, write_assignment

row_groups = load_row_groups(sys.argv[1], None, sys.argv[4] if len(sys.argv) > 4 else None, cost="pruning")
write_assignment(sys.argv[2], greedy(row_groups, int(sys.argv[3])))
