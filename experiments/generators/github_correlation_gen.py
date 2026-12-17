"""Generate the bloom correlation experiment on the github data set: the four cases of generate_correlation.py,
each represented by one github column pair with similar cardinalities.

  unc      org_id & payload_size, payload_size shuffled within each row group (same values and layout as half,
           pairing removed; no real pair is both uncorrelated and of similar cardinality)
  local    payload_number & org_id: Cramér's V 0.00 over the table, but about one pair per value inside a row group
  half     org_id & payload_size: Cramér's V 0.45
  perfect  org_id & payload_repository_id: Cramér's V 0.95, every repository belongs to one organization
           (per row group about as many values as the other pairs; actor_id & payload_repository_id, V 0.94, has
           about 10x more and overloads every bloom)

Every pair gets its own copy of its columns, so a single-column bloom never serves two pairs and every configuration
spends the same space in total. A copy only keeps values on rows where both columns of its pair are present, so all
blooms of a pair cover the same rows, and unc and half have identical single blooms. Rows keep the order of gha/github.csv, so the row groups are those of the full table.

Writes
  gha/github_correlation.csv                       the eight columns
  experiments/sql/sql_queries_github_correlation.sql                 a hit and a miss query group per pair (see generate_correlation.py)
  experiments/statistics/github_correlation/budget_<B>/<config>.csv  the bloom configurations of generate_correlation.py

Usage (from the repository root): python3 experiments/generators/github_correlation_gen.py [count_per_group] [seed]
"""
import os
import random
import sys

import duckdb

CSV_IN = "gha/github.csv"
CSV_OUT = "gha/github_correlation.csv"
SQL_OUT = "experiments/sql/sql_queries_github_correlation.sql"
STAT_DIR = "experiments/statistics/github_correlation"
TABLE = "github_correlation"
ROW_GROUP_SIZE = 8192
BLOOM_BY_WORDS = {4: 27, 8: 28, 16: 29, 25: 25, 33: 26, 50: 22, 66: 23, 100: 6, 200: 24}  # words -> statistic id
BUDGETS = [200, 100, 16]
# case -> (a, b) as columns of the github table; b of unc is payload_size shuffled within each row group
# case -> name in the plots
CASE_NAMES = {"unc": "uncorrelated", "local": "local", "half": "half", "perfect": "near-perfect"}
PAIRS = {
    "unc": ("org_id", "payload_size"),
    "local": ("payload_number", "org_id"),
    "half": ("org_id", "payload_size"),
    "perfect": ("org_id", "payload_repository_id"),
}

count = int(sys.argv[1]) if len(sys.argv) > 1 else 50
seed = int(sys.argv[2]) if len(sys.argv) > 2 else 42
random.seed(seed)

with open("experiments/sql/sql_queries_github.sql") as f:
    lines = f.read().split("\n")
start = next(i for i, l in enumerate(lines) if l.startswith("CREATE TABLE github"))
end = next(i for i in range(start, len(lines)) if lines[i].rstrip().endswith(";"))
create = "\n".join(lines[start:end + 1])

con = duckdb.connect()
con.execute(create)
con.execute(f"COPY github FROM '{CSV_IN}' (FORMAT 'csv', delimiter ',', header 1);")
con.execute(f"CREATE TABLE src AS SELECT rowid AS rid, rowid // {ROW_GROUP_SIZE} AS rg, * FROM github")
con.execute("DROP TABLE github")

columns, select = [], []
for case, (a, b) in PAIRS.items():
    columns += [f"{case}_{a}", f"{case}_{b}"]
    if case == "unc":
        # pair the k-th row of a row group (among rows with both values) with the k-th value of a fixed random
        # order of that row group's b values
        con.execute(f"""CREATE TABLE unc AS
            WITH x AS (SELECT rid, rg, row_number() OVER (PARTITION BY rg ORDER BY rid) k FROM src
                       WHERE {a} IS NOT NULL AND {b} IS NOT NULL),
                 y AS (SELECT rg, {b} AS v, row_number() OVER (PARTITION BY rg ORDER BY hash(rid + {seed} * 1000003)) k
                       FROM src WHERE {a} IS NOT NULL AND {b} IS NOT NULL)
            SELECT rid, v FROM x JOIN y USING (rg, k)""")
        select += [f"CASE WHEN unc.v IS NOT NULL THEN {a} END AS {case}_{a}", f"unc.v AS {case}_{b}"]
    else:
        # keep a pair's values only where both are present: its single blooms then hold the same rows as its pair
        # bloom (otherwise rows with the partner NULL fill the single blooms, e.g. pushes to repositories without
        # an organization add ~3300 values per row group to payload_repository_id)
        both = f"{a} IS NOT NULL AND {b} IS NOT NULL"
        select += [f"CASE WHEN {both} THEN {a} END AS {case}_{a}", f"CASE WHEN {both} THEN {b} END AS {case}_{b}"]
con.execute(f"CREATE TABLE t AS SELECT rid, rg, {', '.join(select)} FROM src LEFT JOIN unc USING (rid) ORDER BY rid")
con.execute("DROP TABLE src")
con.execute(f"COPY (SELECT {', '.join(columns)} FROM t ORDER BY rid) TO '{CSV_OUT}' (HEADER, DELIMITER ',')")
num_rows = con.execute("SELECT count(*) FROM t").fetchone()[0]
num_row_groups = (num_rows + ROW_GROUP_SIZE - 1) // ROW_GROUP_SIZE
print(f"{num_rows} rows, {num_row_groups} row groups", file=sys.stderr)

out = ["SET threads TO 1;",
       "ATTACH 'test.db' (ROW_GROUP_SIZE 8192);",
       "USE test;",
       f"CREATE TABLE {TABLE} (",
       ",\n".join(f"{c:<32}BIGINT" for c in columns),
       ");",
       "",
       "PRAGMA enable_profiling='json';",
       f"PRAGMA profiling_output='profiler/tables/{TABLE}.json';",
       """PRAGMA custom_profiling_settings = '{"STATISTICS_SIZE": "true","EXTRA_INFO": "true"}';""",
       f"COPY {TABLE} FROM '{CSV_OUT}' (FORMAT 'csv', delimiter ',', header 1);",
       "RESET custom_profiling_settings;",
       "RESET custom_profiling_settings;",
       "PRAGMA enable_profiling='json';",
       # the data is loaded with one thread (row groups in CSV order), the queries run with 8
       "SET threads TO 8;",
       ""]
q = 0
groups = []  # NAME=QUERY lines of the .groups file next to SQL_OUT


def group_name(case, kind):
    """Plot label: the case, for a hit also the github columns (broken after & when long), and the kind."""
    if kind == "miss":
        return f"{CASE_NAMES[case]}\\n(miss)"
    columns = " & ".join(PAIRS[case])
    if len(columns) > 25:
        columns = columns.replace(" & ", " &\\n")
    return f"{CASE_NAMES[case]}\\n{columns}\\n({'shuffled, hit' if case == 'unc' else 'hit'})"


for case, (a, b) in PAIRS.items():
    a, b = f"{case}_{a}", f"{case}_{b}"
    rows = con.execute(f"SELECT rg, {a}, {b} FROM t WHERE {a} IS NOT NULL AND {b} IS NOT NULL").fetchall()
    existing = {(va, vb) for _, va, vb in rows}
    by_rg = {}
    for rg, va, vb in rows:
        by_rg.setdefault(rg, []).append((va, vb))
    rgs = sorted(by_rg)
    stats = con.execute(f"""SELECT count(DISTINCT {a}), count(DISTINCT {b}), avg(n) FROM t, (SELECT avg(n) n FROM
        (SELECT count(DISTINCT ({a}, {b})) n FROM t WHERE {a} IS NOT NULL AND {b} IS NOT NULL GROUP BY rg))
        WHERE {a} IS NOT NULL AND {b} IS NOT NULL""").fetchone()
    print(f"  {a} x {b}: {len(rows)} rows, distinct {stats[0]} / {stats[1]}, distinct pairs per row group "
          f"{stats[2]:.0f}", file=sys.stderr)
    for kind in ("hit", "miss"):
        q += 1
        out.append(f"-- q{q}: {a} & {b} ({kind})")
        groups.append(f"{group_name(case, kind)}=q{q}")
        for i in range(count):
            if kind == "hit":
                va, vb = random.choice(rows)[1:]
            else:
                for _ in range(1_000_000):
                    group = by_rg[random.choice(rgs)]
                    va, vb = random.choice(group)[0], random.choice(group)[1]
                    if (va, vb) not in existing:
                        break
                else:
                    sys.exit(f"no absent ({a}, {b}) pair sharing a row group found")
            out.append(f"PRAGMA profiling_output='profiler/q{q}.{i}.json';")
            out.append(f"SELECT COUNT(*) FROM {TABLE} WHERE {a} = {va} AND {b} = {vb};")
out += ["", f"DROP TABLE {TABLE};"]
with open(SQL_OUT, "w") as f:
    f.write("\n".join(out) + "\n")
with open(SQL_OUT.removesuffix(".sql") + ".groups", "w") as f:
    f.write("# Query groups for the plots (plot_experiment.py), written by experiments/generators/github_correlation_gen.py:\n"
            "# one group per line, NAME=QUERY,QUERY; \\n in a name breaks the line.\n" + "\n".join(groups) + "\n")

header = "table_name,rowgroup,col,statistic"
single_cols = range(len(columns))
multi_cols = [f"{2 * i};{2 * i + 1}" for i in range(len(PAIRS))]


def stats(cols, statistic):
    return [f"{TABLE},{rg},{c},{statistic}" for rg in range(num_row_groups) for c in cols]


for budget in BUDGETS:
    bloom = lambda words: BLOOM_BY_WORDS[words]
    sizes = {  # config -> (words per single-column bloom, words per pair bloom); 0 = none
        "single_bloom": (budget // 2, 0),
        "multi_bloom": (0, budget),
        "both_half_bloom": (budget // 4, budget // 2),
        "both_third_bloom": (budget // 3, budget // 3),
    }
    configs = {}
    for name, (single_words, pair_words) in sizes.items():
        if any(w and w not in BLOOM_BY_WORDS for w in (single_words, pair_words)):
            # e.g. thirds of 16 words: no 5-word bloom exists
            print(f"  budget {budget}: skipping {name}, no bloom of {single_words}/{pair_words} words", file=sys.stderr)
            continue
        configs[name] = ((stats(single_cols, bloom(single_words)) if single_words else [])
                         + (stats(multi_cols, bloom(pair_words)) if pair_words else []))
    os.makedirs(f"{STAT_DIR}/budget_{budget}", exist_ok=True)
    for name, rows in configs.items():
        with open(f"{STAT_DIR}/budget_{budget}/{name}.csv", "w") as f:
            f.write("\n".join([header] + rows) + "\n")
