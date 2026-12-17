"""Summarise a run_multi_column.sh run: rows scanned and latency per query group,
statistic size per configuration, and whether all configurations return the same results.
Usage: [SQL_FILE=<queries>] python3 experiments/analysis/multi_column_summary.py <log folder> <config>...
SQL_FILE defaults to experiments/sql/sql_queries_github_multi.sql."""
import filecmp
import json
import os
import re
import sys
from collections import defaultdict

log, configs = sys.argv[1], sys.argv[2:]
groups = {}
with open(os.environ.get("SQL_FILE", "experiments/sql/sql_queries_github_multi.sql")) as f:
    for line in f:
        m = re.match(r"-- (q\d+): (.*)", line)
        if m:
            groups[m.group(1)] = m.group(2)

scanned = {c: defaultdict(list) for c in configs}
latency = {c: defaultdict(list) for c in configs}
qualifying = {c: defaultdict(list) for c in configs}
size = {}
for c in configs:
    d = f"{log}/{c}/profiler"
    for file in os.listdir(d):
        m = re.match(r"(q\d+)\.\d+\.json", file)
        if not m:
            continue
        p = json.load(open(f"{d}/{file}"))
        scanned[c][m.group(1)].append(p["cumulative_filter_input_rows"])
        latency[c][m.group(1)].append(p["latency"])
        qualifying[c][file].append(p["cumulative_rows_in_qualifying_partitions"])
    total = 0
    for file in os.listdir(f"{d}/tables"):
        t = json.load(open(f"{d}/tables/{file}"))
        for child in t["children"]:
            total += sum(s["size_bytes"] for s in child.get("statistics_size", []))
    size[c] = total

avg = lambda l: sum(l) / len(l) if l else float("nan")
w = max(14, max(len(c) for c in configs) + 2)
print("average rows scanned per query")
print(f"{'group':40}" + "".join(f"{c:>{w}}" for c in configs))
for q, name in groups.items():
    print(f"{q + ' ' + name:40}" + "".join(f"{avg(scanned[c][q]):{w}.0f}" for c in configs))
print("\naverage latency per query (ms)")
print(f"{'group':40}" + "".join(f"{c:>{w}}" for c in configs))
for q, name in groups.items():
    print(f"{q + ' ' + name:40}" + "".join(f"{1000 * avg(latency[c][q]):{w}.2f}" for c in configs))
print("\nstatistics size (bytes)")
for c in configs:
    print(f"  {c:{w}} {size[c]}")
print("\nresults identical to", configs[0])
for c in configs[1:]:
    same = filecmp.cmp(f"{log}/{configs[0]}/results.txt", f"{log}/{c}/results.txt", shallow=False)
    print(f"  {c:{w}} {'yes' if same else 'NO'}")
