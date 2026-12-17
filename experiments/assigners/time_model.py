"""Expected query-time model shared by the greedy assigners.

Statistics are assigned per (table, rowgroup, col) partition column, but a query skips a row group if the
statistic of *any* column it filters on prunes it. So the scan time saved on a row group is a coverage
problem, not a sum over its columns: two statistics that prune the row group for the same query save the
scan only once.

For one row group, an element is a set of commands that the same (col, statistic) choices prune (see
coverage.csv in analyser_processor.py); its weight is the scan time those commands save when the row group
is pruned. With statistic s_c assigned to each column c, the row group's benefit is

    benefit = sum of the weights of the elements that some s_c prunes
            - sum over c of num_evaluations(c, s_c) * avg_eval_time(s_c)

i.e. the scan time saved by pruning, minus the time spent evaluating the statistics. The evaluation time is
an upper bound: the analysis evaluates every filter, while a real scan stops at the first column that prunes.
All times are in nanoseconds.

A multi-column (pair) statistic is a slot of its own, keyed by its columns as in statistic files ("3;7"; single
columns are ints). It overlaps with the statistics of its columns like any other column does, which the coverage
handles. Not having a pair statistic costs nothing, so a pair slot gets a NONE option of size 0.

Inputs are the final.csv, timing.json and coverage.csv produced by analyser_processor.py.
"""
import csv
import heapq
import itertools
import json
import os
import re
import sys
from collections import defaultdict

NONE_STATISTIC = 0
# a col:statistic entry of a coverage signature; col is e.g. 3, or 3;7 for a multi-column statistic. Entries are
# separated by spaces (older analyses used ';', which this also reads, as they have no multi-column statistics)
SIGNATURE_ENTRY = re.compile(r"(\d+(?:;\d+)*):(\d+)")


def is_multi_column(col):
    return isinstance(col, str) and ";" in col


def slot(col):
    """The key of a final.csv or signature column: an int for one column, the string "3;7" for several."""
    return col if is_multi_column(col) else int(col)


class RowGroup:
    """The options of one row group's columns and the statistics currently assigned to them."""

    def __init__(self):
        self.options = {}  # col -> {statistic: (size, eval_ns, mask of the elements it prunes)}
        self.weights = []  # element -> time saved when the row group is pruned for it
        self.assigned = {}  # col -> statistic

    def weight(self, mask):
        total = 0.0
        while mask:
            lowest = mask & -mask
            total += self.weights[lowest.bit_length() - 1]
            mask ^= lowest
        return total

    def covered_by_others(self, col):
        mask = 0
        for other, statistic in self.assigned.items():
            if other != col:
                mask |= self.options[other][statistic][2]
        return mask

    def gain(self, col, statistic, others=None):
        """(time gained, extra bytes) of switching col from its current statistic to statistic."""
        if others is None:
            others = self.covered_by_others(col)
        current_size, current_eval, current_mask = self.options[col][self.assigned[col]]
        size, eval_ns, mask = self.options[col][statistic]
        saved = self.weight(mask & ~others) - self.weight(current_mask & ~others)
        return saved - (eval_ns - current_eval), size - current_size

    def benefit(self):
        covered = 0
        eval_ns = 0.0
        for col, statistic in self.assigned.items():
            covered |= self.options[col][statistic][2]
            eval_ns += self.options[col][statistic][1]
        return self.weight(covered) - eval_ns


def load_row_groups(final_csv, timing_json, coverage_csv=None, cost="time"):
    """Returns {(table_name, rowgroup): RowGroup}, with NONE assigned to every column.

    cost "time" weights an element by the scan time it saves and charges evaluation time (the model above);
    cost "pruning" weights it by its number of commands and ignores evaluation time, so the benefit is the
    number of (command, row group) pairs pruned: the pruning-power cost function, without double counting.
    timing_json is only read for cost "time". coverage_csv defaults to the coverage.csv next to final_csv."""
    if cost not in ("time", "pruning"):
        raise ValueError(f"unknown cost {cost!r}")
    if coverage_csv is None:
        coverage_csv = os.path.join(os.path.dirname(final_csv), "coverage.csv")
    if not os.path.exists(coverage_csv):
        sys.exit(f"{coverage_csv} does not exist; regenerate the analysis with analyser_processor.py")
    eval_time = defaultdict(float)
    multi_eval_time = defaultdict(float)
    if cost == "time":
        with open(timing_json) as f:
            timing = json.load(f)
        eval_time.update({s["statistic"]: s["avg_eval_time_ns"] or 0.0 for s in timing["statistics"]})
        # multi-column statistics have the ids of their types, so their times are kept apart
        multi_eval_time.update({s["statistic"]: s["avg_eval_time_ns"] or 0.0
                                for s in timing.get("multi_column_statistics", [])})

    row_groups = defaultdict(RowGroup)
    with open(final_csv, newline="") as f:
        reader = csv.DictReader(f)
        if "num_evaluations" not in reader.fieldnames:
            sys.exit(f"{final_csv} has no num_evaluations column; regenerate it with analyser_processor.py")
        for row in reader:
            row_group = row_groups[(row["table_name"], int(row["rowgroup"]))]
            col = slot(row["col"])
            statistic = int(row["statistic"])
            eval_ns = int(row["num_evaluations"]) * (multi_eval_time if is_multi_column(col) else eval_time)[statistic]
            row_group.options.setdefault(col, {})[statistic] = (int(row["size"]), eval_ns, 0)

    with open(coverage_csv, newline="") as f:
        for row in csv.DictReader(f):
            key = (row["table_name"], int(row["rowgroup"]))
            row_group = row_groups[key]
            element = int(row["element"])
            if element != len(row_group.weights):
                sys.exit(f"{coverage_csv}: elements of {key} are not numbered 0, 1, ... in order")
            row_group.weights.append(float(row["time_saved_ns"] if cost == "time" else row["num_commands"]))
            for col, statistic in SIGNATURE_ENTRY.findall(row["signature"]):
                col, statistic = slot(col), int(statistic)
                size, eval_ns, mask = row_group.options[col][statistic]
                row_group.options[col][statistic] = (size, eval_ns, mask | (1 << element))

    for key, row_group in row_groups.items():
        for col, statistics in row_group.options.items():
            if is_multi_column(col):
                statistics.setdefault(NONE_STATISTIC, (0, 0.0, 0))
            if NONE_STATISTIC not in statistics:
                sys.exit(f"partition {key + (col,)} has no NONE ({NONE_STATISTIC}) statistic in {final_csv}")
            row_group.assigned[col] = NONE_STATISTIC
    return row_groups


def _priority(gain, extra_size):
    """Heap priority of an upgrade (smaller pops first), or None if it does not improve time."""
    if gain <= 0:
        return None
    if extra_size <= 0:  # faster and not larger: take it before anything that costs bytes
        return (float("-inf"), -gain)
    return (-gain / extra_size, -gain)


def greedy(row_groups, budget):
    """Greedily applies the statistic upgrade with the largest gain per extra byte until none fits or gains.

    Every column starts with NONE, which has to fit in the budget. The gain of a statistic on a column only
    counts the elements that the row group's other columns do not already prune."""
    for row_group in row_groups.values():
        for statistics in row_group.options.values():
            budget -= statistics[NONE_STATISTIC][0]

    # The gain of an option changes when the statistic on another column of its row group changes which
    # elements that column prunes, and it can go up as well as down. So the heap is kept exact: whenever a
    # column's statistic changes, every option whose gain may have changed is recomputed and pushed again with
    # a new version, and entries with an older version are skipped when popped.
    version = {}
    counter = itertools.count()  # tie-breaker, so that heap entries never compare options

    def entry(key, col, statistic, others):
        """The heap entry of an option with a fresh version, or None if it is not worth taking now."""
        option = (key, col, statistic)
        version[option] = version.get(option, 0) + 1
        row_group = row_groups[key]
        if statistic == row_group.assigned[col]:
            return None
        gain, extra_size = row_group.gain(col, statistic, others)
        prio = _priority(gain, extra_size)
        if prio is None or extra_size > budget:
            return None
        return (prio, next(counter), version[option], option)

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
        _, _, entry_version, option = heapq.heappop(pq)
        if entry_version != version[option]:
            continue
        key, col, statistic = option
        row_group = row_groups[key]
        current = row_group.options[col][row_group.assigned[col]]
        extra_size = row_group.options[col][statistic][0] - current[0]
        if extra_size > budget:
            continue  # the budget only shrinks; the option is pushed again if its column changes
        budget -= extra_size
        row_group.assigned[col] = statistic
        changed = current[2] ^ row_group.options[col][statistic][2]

        # The gain of (other_col, s) depends on the elements the other columns cover only through the elements
        # that s or other_col's current statistic prune.
        for other_col, statistics in row_group.options.items():
            if other_col == col or statistics[row_group.assigned[other_col]][2] & changed:
                affected = list(statistics)
            else:
                affected = [s for s, (_, _, mask) in statistics.items() if mask & changed]
            if affected:
                others = row_group.covered_by_others(other_col)
                for other_statistic in affected:
                    new_entry = entry(key, other_col, other_statistic, others)
                    if new_entry:
                        heapq.heappush(pq, new_entry)
    return row_groups


def write_assignment(out_path, row_groups_or_mapping):
    """Writes {(table_name, rowgroup): RowGroup} or {(table_name, rowgroup, col): statistic}.

    A pair slot left at NONE gets no line: without a line there is no pair statistic."""
    if all(isinstance(value, RowGroup) for value in row_groups_or_mapping.values()):
        mapping = {
            (table_name, rowgroup, col): statistic
            for (table_name, rowgroup), row_group in row_groups_or_mapping.items()
            # single columns (ints) first, then the pair slots
            for col, statistic in sorted(row_group.assigned.items(), key=lambda item: (is_multi_column(item[0]), item[0]))
            if not (is_multi_column(col) and statistic == NONE_STATISTIC)
        }
    else:
        mapping = row_groups_or_mapping
    with open(out_path, "w+") as out:
        out.write("table_name,rowgroup,col,statistic\n")
        for (table_name, rowgroup, col), statistic in mapping.items():
            out.write(f"{table_name},{rowgroup},{col},{statistic}\n")
