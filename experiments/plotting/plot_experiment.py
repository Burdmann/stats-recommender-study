"""Plots of an experiment run, for every runner: run_experiments.sh, run_correlation.sh and run_multi_column.sh call
this at the end.

The configurations come from the run's processed/pruning.csv: every configuration this file knows (PLOT_SETS) and
the run has is plotted, with its label and colour, so older runs with fewer configurations plot as well. A plot set
with no configuration in the run is skipped:
  approaches          processed/                    every approach per size scale (run_experiments.sh)
  greedy_comparison   processed/greedy_comparison/  the greedy assigners (run_experiments.sh)
  bloom_split         processed/                    single vs pair bloom filters (correlation, multi-column)

The query groups come from the .groups file next to the SQL file (sql_queries_github.sql ->
sql_queries_github.groups): one NAME=QUERY,QUERY per line, \\n in a name breaks the line, # starts a comment. The
query generators write it for the queries they generate. Without a .groups file every query is plotted on its own.

Usage: plot_experiment.py <folder> <sql_file>
"""
import os
import re
import subprocess
import sys

folder, sql_file = sys.argv[1:3]
processed = os.path.join(folder, "processed")
script_dir = os.path.dirname(os.path.abspath(__file__))

# plot set -> (output subfolder, [(configuration with {s} for the size scale, label, colour or None)])
# The configurations of a set are plotted in this order, per scale.
PLOT_SETS = {
    "approaches": ("", [
        ("MIN_MAX", "Min/max", None),
        ("CLUSTER_{s}", "Min/max clusters", None),
        ("BLOOM_{s}", "Bloom filter", None),
        ("NULLSPACE_{s}", "Nullspace", None),
        ("OCCUPANCY_{s}", "Occupancy", None),
        ("NGRAM_{s}", "N-Gram", None),
        ("GREEDY_{s}", "Greedy", None),
        ("DICTIONARY", "Dictionary", None),
    ]),
    "greedy_comparison": ("greedy_comparison", [
        ("GREEDY_{s}", "Greedy (time model)", None),
        ("GREEDY_PRUNING_{s}", "Greedy (pruning per byte)", "#7BC67E"),
        ("GREEDY_SIMPLE_{s}", "Greedy (simple)", "#556B2F"),
    ]),
    "bloom_split": ("", [
        ("SINGLE_BLOOM_{s}", "Single", "#CA0000"),
        ("MULTI_BLOOM_{s}", "Pair", "#c5b0d5"),
        ("BOTH_BLOOM_{s}", "Single + pair", "#ff7f0e"),
        ("BOTH_HALF_BLOOM_{s}", "Pair 50% + single 25% each", "#ff7f0e"),
        ("BOTH_THIRD_BLOOM_{s}", "Pair + single, 33% each", "#bcbd22"),
        ("GREEDY_{s}", "Greedy (time model)", "#556B2F"),
        ("GREEDY_PRUNING_{s}", "Greedy (pruning per byte)", "#7BC67E"),
    ]),
}

with open(os.path.join(processed, "pruning.csv")) as f:
    available = f.readline().strip().split(",")[3:]  # after Measurement,Unit,Query
    queries = {line.split(",")[2] for line in f if line.strip()}
scales = sorted({m.group(1) for c in available if (m := re.search(r"_(\d+)$", c))}, key=int)

groups = []
groups_file = re.sub(r"\.sql$", "", sql_file) + ".groups"
if os.path.exists(groups_file):
    with open(groups_file) as f:
        for line in f:
            line = line.rstrip("\n")
            if not line.strip() or line.startswith("#"):
                continue
            # an older run can lack queries of the current SQL file: leave them out
            group_name, members = line.rsplit("=", 1)
            members = [query for query in members.split(",") if query.strip() in queries]
            if members:
                groups += ["--group", f"{group_name}={','.join(members)}"]
else:
    print(f"plot_experiment.py: no {groups_file}, plotting every query on its own", file=sys.stderr)

for name, (subfolder, entries) in PLOT_SETS.items():
    args = []
    taken = set()
    for scale in scales:
        for configuration, label, color in entries:
            configuration = configuration.format(s=scale)
            if configuration not in available or configuration in taken:
                continue  # MIN_MAX and DICTIONARY have no scale: take them once
            taken.add(configuration)
            args.append(f"--configuration={configuration}={label}")
            if color:
                args.append(f"--color={configuration}={color}")
    configurations = len(taken)
    if configurations < (2 if name == "greedy_comparison" else 1):
        continue
    if subfolder:
        args.append(f"--output-dir={os.path.join(processed, subfolder)}")
    print(f"plot_experiment.py: {name}, {configurations} configurations", file=sys.stderr)
    for script in ("plot_time_breakdown.py", "plot_pruning.py"):
        subprocess.run([sys.executable, os.path.join(script_dir, script), processed] + groups + args, check=True)
