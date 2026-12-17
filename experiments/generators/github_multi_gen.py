"""Generate the multi-column bloom filter experiment for the github data set.

Writes
  experiments/sql/sql_queries_github_multi.sql            queries with the same setup as sql_queries_github.sql
  experiments/statistics/multi_column/single_bloom.csv    single-column blooms on every queried column
  experiments/statistics/multi_column/multi_bloom.csv     one bloom per queried column pair
  experiments/statistics/multi_column/both_bloom.csv      union of the two files above

Every column pair gets two query groups:
  hit   the pair is taken from one row, so the combination exists
  miss  both values come from the same row group (so every single-column
        bloom on that row group says "maybe"), but the pair never occurs
        together anywhere in the table. Only a pair bloom can prune these.

Usage (from the repository root): python3 experiments/generators/github_multi_gen.py [count_per_group] [seed]
"""
import os
import random
import sys

import duckdb

CSV = "gha/github.csv"
SQL_OUT = "experiments/sql/sql_queries_github_multi.sql"
STAT_DIR = "experiments/statistics/multi_column"
ROW_GROUP_SIZE = 8192
BLOOM = 6  # BLOOM_MEDIUM

COLUMNS = ["id", "type", "created_at", "actor_id", "actor_login", "repo_id", "repo_name", "org_id",
           "org_login", "payload", "payload_repository_id", "payload_push_id", "payload_size",
           "payload_distinct_size", "payload_ref", "payload_action", "payload_ref_type", "payload_number"]

PAIRS = [
    ("actor_id", "repo_id"),
    ("repo_id", "org_id"),
    ("type", "actor_login"),
]

count = int(sys.argv[1]) if len(sys.argv) > 1 else 50
random.seed(int(sys.argv[2]) if len(sys.argv) > 2 else 42)

with open("experiments/sql/sql_queries_github.sql") as f:
    lines = f.read().split("\n")
# the setup ends with the PRAGMA enable_profiling that follows RESET custom_profiling_settings
setup_end = next(i for i, l in enumerate(lines) if l.startswith("RESET custom_profiling_settings")) + 2
setup = lines[:setup_end]
start = next(i for i, l in enumerate(setup) if l.startswith("CREATE TABLE github"))
end = next(i for i in range(start, len(setup)) if setup[i].rstrip().endswith(";"))
create = "\n".join(setup[start:end + 1])

con = duckdb.connect()
con.execute("SET threads TO 1;")  # keep insertion order identical to the experiment
con.execute(create)
con.execute(f"COPY github FROM '{CSV}' (FORMAT 'csv', delimiter ',', header 1);")
num_rows = con.execute("SELECT COUNT(*) FROM github").fetchone()[0]
num_row_groups = (num_rows + ROW_GROUP_SIZE - 1) // ROW_GROUP_SIZE
print(f"{num_rows} rows, {num_row_groups} row groups", file=sys.stderr)


def fmt(v):
    if isinstance(v, str):
        return "'" + v.replace("'", "''") + "'"
    return str(v)


def random_row(a, b, rg=None):
    where = f'"{a}" IS NOT NULL AND "{b}" IS NOT NULL'
    if rg is not None:
        where += f" AND rowid // {ROW_GROUP_SIZE} = {rg}"
    return con.execute(
        f'SELECT * FROM (SELECT rowid // {ROW_GROUP_SIZE}, "{a}", "{b}" FROM github WHERE {where}) '
        f'USING SAMPLE 1 ROWS').fetchone()


def pair_exists(a, b, va, vb):
    return con.execute(f'SELECT COUNT(*) FROM github WHERE "{a}" = ? AND "{b}" = ?', [va, vb]).fetchone()[0] > 0


def hit(a, b):
    _, va, vb = random_row(a, b)
    return va, vb


def miss(a, b):
    while True:
        rg, va, _ = random_row(a, b)
        _, _, vb = random_row(a, b, rg)
        if not pair_exists(a, b, va, vb):
            return va, vb


out = setup[:] + ["SET threads TO 8;"]  # loaded with one thread (see the setup), queried with 8
q = 0
groups = []  # NAME=QUERY lines of the .groups file next to SQL_OUT
for a, b in PAIRS:
    for kind, gen in (("hit", hit), ("miss", miss)):
        q += 1
        print(f"q{q}: {a} & {b} ({kind})", file=sys.stderr)
        out.append(f"-- q{q}: {a} & {b} ({kind})")
        groups.append(f"{a} & {b}\\n({kind})=q{q}")
        for i in range(count):
            va, vb = gen(a, b)
            out.append(f"PRAGMA profiling_output='profiler/q{q}.{i}.json';")
            out.append(f'SELECT COUNT(*) FROM github WHERE {a} = {fmt(va)} AND {b} = {fmt(vb)};')
out += ["", "DROP TABLE github;"]
with open(SQL_OUT, "w") as f:
    f.write("\n".join(out) + "\n")
with open(SQL_OUT.removesuffix(".sql") + ".groups", "w") as f:
    f.write("# Query groups for the plots (plot_experiment.py), written by experiments/generators/github_multi_gen.py:\n"
            "# one group per line, NAME=QUERY,QUERY; \\n in a name breaks the line.\n" + "\n".join(groups) + "\n")

single_cols = sorted({COLUMNS.index(c) for p in PAIRS for c in p})
multi_cols = [";".join(str(COLUMNS.index(c)) for c in p) for p in PAIRS]
header = "table_name,rowgroup,col,statistic"
single = [f"github,{rg},{c},{BLOOM}" for rg in range(num_row_groups) for c in single_cols]
multi = [f"github,{rg},{c},{BLOOM}" for rg in range(num_row_groups) for c in multi_cols]
os.makedirs(STAT_DIR, exist_ok=True)
for name, rows in (("single_bloom", single), ("multi_bloom", multi), ("both_bloom", single + multi)):
    with open(f"{STAT_DIR}/{name}.csv", "w") as f:
        f.write("\n".join([header] + rows) + "\n")
