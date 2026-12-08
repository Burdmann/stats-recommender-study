import duckdb
import json
import sys
import os

# Usage: analyser_processor.py <out.csv> <timing_out.json> <name1> <log1> [<name2> <log2> ...]
OUT_FILE = sys.argv[1]
TIMING_OUT_FILE = sys.argv[2]
rest = sys.argv[3:]
names,in_files = rest[::2],rest[1::2]

EMPTY_SIZE = 0
# FilterPropagateResult values that mean the partition was pruned (FILTER_ALWAYS_FALSE, FILTER_FALSE_OR_NULL)
PRUNED_RESULTS = "(2,4)"

if os.path.exists("test.db"):
    os.remove("test.db")
duckdb.execute("ATTACH 'test.db'")
duckdb.execute("USE test")
duckdb.execute(f"CREATE TABLE result (table_name VARCHAR, rowgroup INT, col INT, statistic INT,statistic_alias VARCHAR, size HUGEINT, pruning_power INT, num_evaluations INT);")

# Pooled over all runs: time spent scanning rows and the number of partitions that were actually scanned
total_scan_time_ns = 0
total_scanned_partitions = 0
per_statistic_timing = []

for idx,(in_file,name) in enumerate(zip(in_files,names)):
    duckdb.execute(f"CREATE OR REPLACE TABLE tbl AS SELECT * FROM read_csv('{in_file}',max_line_size=100000000);")
    duckdb.execute("CREATE OR REPLACE TABLE sizes AS SELECT Data->>'table_id' AS table_name,CAST(Data->'rowgroup' AS INT) AS rowgroup,CAST(Data->'column' AS INT) AS col,CAST(Data->'size' AS HUGEINT) AS size FROM tbl WHERE Type='END_INITIALISE_ADDITIONAL_STATS';")

    duckdb.execute(f"""
                    INSERT INTO result
                    SELECT sizes.table_name AS table_name, sizes.rowgroup AS rowgroup,sizes.col AS col,{idx} as statistic,'{name}' AS statistic_alias,size,COALESCE(pruning_power,0),COALESCE(num_evaluations,0)
                    FROM (
                        sizes LEFT JOIN (
                            SELECT Data->>'table_id' AS table_name, CAST(Data->'rowgroup' AS INT) AS rowgroup,CAST(Data->'column' AS INT) AS col, countif(CAST(Data->'result' AS INT) IN {PRUNED_RESULTS}) AS pruning_power, count(*) AS num_evaluations
                            FROM tbl
                            WHERE Type='EVAL_STATISTICS'
                            GROUP BY (table_name,rowgroup,col)
                        ) t2
                        ON sizes.rowgroup = t2.rowgroup AND sizes.col = t2.col AND sizes.table_name = t2.table_name
                    );""")

    # ---- Time spent evaluating statistics (one EVAL_STATISTICS line per evaluated column of a partition) ----
    duckdb.execute("""
                    CREATE OR REPLACE TABLE evals AS
                    SELECT CommandID, Data->>'table_id' AS table_name, CAST(Data->'rowgroup' AS INT) AS rowgroup,
                           CAST(Data->'result' AS INT) AS result, CAST(Data->'eval_time' AS UBIGINT) AS eval_time
                    FROM tbl WHERE Type='EVAL_STATISTICS';""")
    num_evals, avg_eval_time_ns, total_eval_time_ns = duckdb.execute(
        "SELECT count(eval_time), avg(eval_time), COALESCE(sum(eval_time),0) FROM evals;").fetchone()
    per_statistic_timing.append({
        "statistic": idx,
        "statistic_alias": name,
        "num_evaluations": num_evals,
        "avg_eval_time_ns": avg_eval_time_ns,
        "total_eval_time_ns": int(total_eval_time_ns),
    })

    # ---- Time spent scanning rows, per scanned (= evaluated and not pruned) partition ----
    # A partition is pruned in a command if any of its evaluated columns pruned it.
    # Only commands that evaluated statistics are used: commands without filters scan without being logged here.
    scan_time_ns, scanned_partitions = duckdb.execute(f"""
                    WITH partitions AS (
                        SELECT CommandID, table_name, rowgroup, bool_or(result IN {PRUNED_RESULTS}) AS pruned
                        FROM evals GROUP BY ALL
                    ), scanned AS (
                        SELECT CommandID, count(*) FILTER (WHERE NOT pruned) AS scanned_partitions
                        FROM partitions GROUP BY CommandID
                    ), scan_times AS (
                        SELECT CommandID, CAST(Data->>'time' AS UBIGINT) AS scan_time
                        FROM tbl WHERE Type='SCAN_TIME'
                    )
                    SELECT COALESCE(sum(scan_time),0), COALESCE(sum(scanned_partitions),0)
                    FROM scanned JOIN scan_times USING (CommandID)
                    WHERE scanned_partitions > 0;""").fetchone()
    total_scan_time_ns += int(scan_time_ns)
    total_scanned_partitions += int(scanned_partitions)

duckdb.execute(f"COPY result TO '{OUT_FILE}';")

# Pruning a partition saves the time it would otherwise have taken to scan it.
timing = {
    "avg_time_saved_per_pruned_partition_ns":
        total_scan_time_ns / total_scanned_partitions if total_scanned_partitions > 0 else None,
    "total_scan_time_ns": total_scan_time_ns,
    "total_scanned_partitions": total_scanned_partitions,
    "statistics": per_statistic_timing,
}
with open(TIMING_OUT_FILE, "w") as f:
    json.dump(timing, f, indent=2)
