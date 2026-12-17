"""Generate the correlation experiment for the multi-column bloom filter.

One table with three independent column pairs (<case>_a, <case>_b) that differ only in how b relates to a:
  unc      b drawn independently of a
  local    fixed partner per a value inside a row group, a new random pairing in every row group
           (correlated where it matters for pruning, close to uncorrelated globally)
  half     b = pi(a) in a random half of the rows, otherwise a random value of the row group's b values
           (cramer's V about 0.5)
  perfect  b = pi(a) for one global bijection pi (functional dependency both ways)

Every column has the same global cardinality C and exactly D distinct values in every row group, so all
single-column blooms hold the same number of entries and have the same false positive rate. Only the
number of distinct (a, b) pairs per row group differs: about min(rows, D^2) for unc, D for local and perfect,
in between for half.

Every bloom configuration spends the same space B on each queried pair, for B in BUDGETS (64-bit words):
  single_bloom      a B/2 bloom on every column
  multi_bloom       a B bloom per pair
  both_half_bloom   a B/2 bloom per pair + a B/4 bloom on every column
  both_third_bloom  a B/3 bloom per pair and on every column (rounded down)

Writes
  correlation/data.csv                                        the table
  experiments/sql/sql_queries_correlation.sql                 the queries
  experiments/statistics/correlation/budget_<B>/<config>.csv  the bloom configurations above

Every pair gets two query groups:
  hit   the pair is taken from one row, so the combination exists
  miss  both values come from the same row group (so every single-column bloom on that row group says
        "maybe"), but the pair never occurs together anywhere in the table. With few values and weak correlation
        every such pair occurs somewhere; the group is then skipped, keeping the numbering of the others.

Usage (from the repository root): python3 experiments/generators/generate_correlation.py [count_per_group] [seed] [C] [D]
"""
import os
import sys

import numpy as np

ROW_GROUP_SIZE = 8192
ROW_GROUPS = 480
C = int(sys.argv[3]) if len(sys.argv) > 3 else 1009  # global cardinality of every column
D = int(sys.argv[4]) if len(sys.argv) > 4 else 500  # distinct values per column per row group; D / C is the
# share of row groups every value occurs in, i.e. how little the single-column blooms can prune
BLOOM_BY_WORDS = {25: 25, 33: 26, 50: 22, 66: 23, 100: 6, 200: 24}  # words -> statistic id (W25 ... BLOOM_MEDIUM ...)
BUDGETS = [200, 100]
DIR = "correlation"  # the data
STAT_DIR = "experiments/statistics/correlation"
SQL_OUT = "experiments/sql/sql_queries_correlation.sql"
TABLE = "correlation"
CASES = ["unc", "local", "half", "perfect"]
# case -> name in the plots
CASE_NAMES = {"unc": "uncorrelated", "local": "local correlation", "half": "half correlation",
              "perfect": "perfect correlation"}
PAIRS = [(f"{c}_a", f"{c}_b") for c in CASES]
COLUMNS = [col for pair in PAIRS for col in pair]

count = int(sys.argv[1]) if len(sys.argv) > 1 else 50
seed = int(sys.argv[2]) if len(sys.argv) > 2 else 42
rng = np.random.default_rng(seed)
# one generator per case, so adding a case leaves the data of the others unchanged
case_rng = {case: np.random.default_rng([seed, i]) for i, case in enumerate(["unc", "local", "perfect", "half"])}

n = ROW_GROUPS * ROW_GROUP_SIZE
perm = rng.permutation(C)
data = {c: np.empty(n, dtype=np.int64) for c in COLUMNS}


def indices(r):
    # every index 0..D-1 occurs once, the rest uniform: exactly D distinct values per row group
    return r.permutation(np.concatenate([np.arange(D), r.integers(D, size=ROW_GROUP_SIZE - D)]))


for rg in range(ROW_GROUPS):
    s = slice(rg * ROW_GROUP_SIZE, (rg + 1) * ROW_GROUP_SIZE)
    for case in CASES:
        r = case_rng[case]
        idx, a_set = indices(r), r.choice(C, D, replace=False)
        data[f"{case}_a"][s] = a_set[idx]
        if case == "unc":
            b = r.choice(C, D, replace=False)[indices(r)]
        elif case == "local":
            b = r.choice(C, D, replace=False)[idx]  # random order = random bijection a_set -> set
        elif case == "half":
            # every partner index stays used, so b still has exactly D values per row group
            noise = r.random(ROW_GROUP_SIZE) < 0.5
            b = perm[a_set][np.where(noise, indices(r), idx)]
        else:
            b = perm[a_set][idx]
        data[f"{case}_b"][s] = b

os.makedirs(DIR, exist_ok=True)
np.savetxt(f"{DIR}/data.csv", np.column_stack([data[c] for c in COLUMNS]), fmt="%d", delimiter=",",
           header=",".join(COLUMNS), comments="")

rg_of = np.arange(n) // ROW_GROUP_SIZE
print(f"{n} rows, {ROW_GROUPS} row groups, C={C}, D={D}", file=sys.stderr)
for c in COLUMNS:
    print(f"  {c:15s} distinct {len(np.unique(data[c]))}, per row group "
          f"{len(np.unique(rg_of * C + data[c])) / ROW_GROUPS:.0f}", file=sys.stderr)


def hit(a, b):
    r = rng.integers(n)
    return data[a][r], data[b][r]


def miss_candidates(a, b):
    """All (x, y) that share a row group but never occur together, as flat indices x * C + y."""
    present = lambda col: np.bincount(rg_of * C + data[col], minlength=ROW_GROUPS * C).reshape(ROW_GROUPS, C) > 0
    together = present(a).T.astype(np.float32) @ present(b).astype(np.float32) > 0
    together[data[a], data[b]] = False  # pairs that occur in some row
    return np.flatnonzero(together)


out = ["SET threads TO 1;",
       "ATTACH 'test.db' (ROW_GROUP_SIZE 8192);",
       "USE test;",
       f"CREATE TABLE {TABLE} (",
       ",\n".join(f"{c:<16}BIGINT" for c in COLUMNS),
       ");",
       "",
       "PRAGMA enable_profiling='json';",
       f"PRAGMA profiling_output='profiler/tables/{TABLE}.json';",
       """PRAGMA custom_profiling_settings = '{"STATISTICS_SIZE": "true","EXTRA_INFO": "true"}';""",
       f"COPY {TABLE} FROM '{DIR}/data.csv' (FORMAT 'csv', delimiter ',', header 1);",
       "RESET custom_profiling_settings;",
       "RESET custom_profiling_settings;",
       "PRAGMA enable_profiling='json';",
       # the data is loaded with one thread (row groups in CSV order), the queries run with 8
       "SET threads TO 8;",
       ""]
q = 0
groups = []  # NAME=QUERY lines of the .groups file next to SQL_OUT
for a, b in PAIRS:
    pairs = data[a] * C + data[b]
    candidates = miss_candidates(a, b)
    print(f"  {a} x {b}: distinct pairs per row group {len(np.unique(rg_of * C * C + pairs)) / ROW_GROUPS:.0f}, "
          f"absent pairs sharing a row group {len(candidates)}", file=sys.stderr)
    for kind in ("hit", "miss"):
        q += 1
        if kind == "miss" and len(candidates) == 0:
            print(f"  q{q} skipped: every ({a}, {b}) pair that shares a row group occurs", file=sys.stderr)
            out.append(f"-- skipped q{q}: {a} & {b} ({kind}), every pair sharing a row group occurs")
            continue
        out.append(f"-- q{q}: {a} & {b} ({kind})")
        groups.append(f"{CASE_NAMES[a[:-len('_a')]]}\\n({kind})=q{q}")
        for i in range(count):
            if kind == "hit":
                va, vb = hit(a, b)
            else:
                va, vb = divmod(candidates[rng.integers(len(candidates))], C)
            out.append(f"PRAGMA profiling_output='profiler/q{q}.{i}.json';")
            out.append(f"SELECT COUNT(*) FROM {TABLE} WHERE {a} = {va} AND {b} = {vb};")
out += ["", f"DROP TABLE {TABLE};"]
with open(SQL_OUT, "w") as f:
    f.write("\n".join(out) + "\n")
with open(SQL_OUT.removesuffix(".sql") + ".groups", "w") as f:
    f.write("# Query groups for the plots (plot_experiment.py), written by experiments/generators/generate_correlation.py:\n"
            "# one group per line, NAME=QUERY,QUERY; \\n in a name breaks the line.\n" + "\n".join(groups) + "\n")

header = "table_name,rowgroup,col,statistic"
single_cols = range(len(COLUMNS))
multi_cols = [f"{COLUMNS.index(a)};{COLUMNS.index(b)}" for a, b in PAIRS]


def stats(cols, statistic):
    return [f"{TABLE},{rg},{c},{statistic}" for rg in range(ROW_GROUPS) for c in cols]


for budget in BUDGETS:
    bloom = lambda words: BLOOM_BY_WORDS[words]
    configs = {
        "single_bloom": stats(single_cols, bloom(budget // 2)),
        "multi_bloom": stats(multi_cols, bloom(budget)),
        "both_half_bloom": stats(single_cols, bloom(budget // 4)) + stats(multi_cols, bloom(budget // 2)),
        "both_third_bloom": stats(single_cols, bloom(budget // 3)) + stats(multi_cols, bloom(budget // 3)),
    }
    os.makedirs(f"{STAT_DIR}/budget_{budget}", exist_ok=True)
    for name, rows in configs.items():
        with open(f"{STAT_DIR}/budget_{budget}/{name}.csv", "w") as f:
            f.write("\n".join([header] + rows) + "\n")
