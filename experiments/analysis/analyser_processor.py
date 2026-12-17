import duckdb
import json
import sys
import os

# Usage: analyser_processor.py <out.csv> <timing_out.json> <name1> <log1> [<name2> <log2> ...]
# The statistic id of a run is its position in the argument list, so the runs of analyser.sh (-statistic 0..21) are
# given in that order. A run named PAIR_<name> is a pair-statistic run: a -statistic-file run whose multi-column
# statistics (e.g. "3;7") all have the type of the run called <name>, which is their statistic id. Only its
# multi-column statistics are used; its single-column statistics only count towards the scan times.
OUT_FILE = sys.argv[1]
TIMING_OUT_FILE = sys.argv[2]
rest = sys.argv[3:]
names,in_files = rest[::2],rest[1::2]

PAIR_PREFIX = "PAIR_"
def statistic_id(idx, name):
    """The statistic id of the run at idx: its own index, or for PAIR_<name> the index of the run called <name>."""
    if not name.startswith(PAIR_PREFIX):
        return idx
    single_name = name[len(PAIR_PREFIX):]
    if single_name not in names:
        sys.exit(f"{name}: there is no run called {single_name} to take the statistic id from")
    return names.index(single_name)

EMPTY_SIZE = 0
# FilterPropagateResult values that mean the partition was pruned (FILTER_ALWAYS_FALSE, FILTER_FALSE_OR_NULL)
PRUNED_RESULTS = "(2,4)"

if os.path.exists("test.db"):
    os.remove("test.db")
duckdb.execute("ATTACH 'test.db'")
duckdb.execute("USE test")
# col is a column ("3") or, for a multi-column statistic, its columns separated by ';' ("3;7"), as in statistic files
duckdb.execute("CREATE TABLE sizes_all (statistic INT, statistic_alias VARCHAR, table_name VARCHAR, rowgroup INT, col VARCHAR, size HUGEINT);")
duckdb.execute("CREATE TABLE evals_all (statistic INT, CommandID BIGINT, table_name VARCHAR, rowgroup INT, col VARCHAR, pruned BOOLEAN);")
duckdb.execute("CREATE TABLE command_scans (statistic INT, CommandID BIGINT, scan_time UBIGINT, scanned_partitions BIGINT);")

per_statistic_timing = []
multi_column_timing = []

for idx,(in_file,name) in enumerate(zip(in_files,names)):
    statistic = statistic_id(idx, name)
    is_pair_run = name.startswith(PAIR_PREFIX)
    # the statistics this run contributes: its multi-column statistics in a pair run, its single-column ones otherwise
    size_type, column_field = (("END_INITIALISE_MULTI_COLUMN_STATS", "columns") if is_pair_run
                               else ("END_INITIALISE_ADDITIONAL_STATS", "column"))
    duckdb.execute(f"CREATE OR REPLACE TABLE tbl AS SELECT * FROM read_csv('{in_file}',max_line_size=100000000);")
    duckdb.execute(f"""
                    INSERT INTO sizes_all
                    SELECT {statistic}, '{name}', Data->>'table_id', CAST(Data->'rowgroup' AS INT), Data->>'{column_field}', CAST(Data->'size' AS HUGEINT)
                    FROM tbl WHERE Type='{size_type}';""")

    # ---- One EVAL_STATISTICS line per evaluated column of a partition, and one EVAL_MULTI_COLUMN_STATISTICS line
    # per evaluated multi-column statistic (only those whose first column the command filters on) ----
    duckdb.execute(f"""
                    CREATE OR REPLACE TABLE evals AS
                    SELECT CommandID, Data->>'table_id' AS table_name, CAST(Data->'rowgroup' AS INT) AS rowgroup,
                           COALESCE(Data->>'column', Data->>'columns') AS col, Type='EVAL_MULTI_COLUMN_STATISTICS' AS multi_column,
                           CAST(Data->'result' AS INT) IN {PRUNED_RESULTS} AS pruned, CAST(Data->'eval_time' AS UBIGINT) AS eval_time
                    FROM tbl WHERE Type IN ('EVAL_STATISTICS', 'EVAL_MULTI_COLUMN_STATISTICS');""")
    if is_pair_run and not duckdb.execute("SELECT count(*) FROM evals WHERE multi_column").fetchone()[0]:
        sys.exit(f"{in_file} ({name}) has no multi-column statistic evaluations")
    duckdb.execute(f"INSERT INTO evals_all SELECT {statistic}, CommandID, table_name, rowgroup, col, pruned FROM evals WHERE multi_column = {is_pair_run};")

    # ---- Time spent evaluating statistics ----
    num_evals, avg_eval_time_ns, total_eval_time_ns = duckdb.execute(
        f"SELECT count(eval_time), avg(eval_time), COALESCE(sum(eval_time),0) FROM evals WHERE multi_column = {is_pair_run};").fetchone()
    (multi_column_timing if is_pair_run else per_statistic_timing).append({
        "statistic": statistic,
        "statistic_alias": name,
        "num_evaluations": num_evals,
        "avg_eval_time_ns": avg_eval_time_ns,
        "total_eval_time_ns": int(total_eval_time_ns),
    })

    # ---- Time spent scanning rows per command, and the partitions it scanned (= evaluated and not pruned) ----
    # A partition is pruned in a command if any of its evaluated (single- or multi-column) statistics pruned it.
    # Only commands that evaluated statistics are used: commands without filters scan without being logged here.
    duckdb.execute(f"""
                    INSERT INTO command_scans
                    WITH partitions AS (
                        SELECT CommandID, table_name, rowgroup, bool_or(pruned) AS pruned
                        FROM evals GROUP BY ALL
                    ), scanned AS (
                        SELECT CommandID, count(*) FILTER (WHERE NOT pruned) AS scanned_partitions
                        FROM partitions GROUP BY CommandID
                    ), scan_times AS (
                        SELECT CommandID, CAST(Data->>'time' AS UBIGINT) AS scan_time
                        FROM tbl WHERE Type='SCAN_TIME'
                    )
                    SELECT {idx}, CommandID, scan_time, scanned_partitions
                    FROM scanned JOIN scan_times USING (CommandID);""")

# Pruning a partition saves the time the command would otherwise have spent scanning it. That time differs a
# lot between commands (a LIKE on a long string column costs far more per partition than an integer equality),
# so it is measured per command. Every run executes the same commands, so a command's scan time per scanned
# partition is pooled over all runs; this also covers runs in which the command pruned every partition.
# Commands that never scanned a partition in any run fall back to the average over all commands.
total_scan_time_ns, total_scanned_partitions = duckdb.execute("""
                SELECT COALESCE(sum(scan_time),0), COALESCE(sum(scanned_partitions),0)
                FROM command_scans WHERE scanned_partitions > 0;""").fetchone()
avg_time_saved = total_scan_time_ns / total_scanned_partitions if total_scanned_partitions > 0 else None
duckdb.execute("""
                CREATE TABLE command_saving AS
                SELECT CommandID, sum(scan_time) / sum(scanned_partitions) AS time_saved_ns
                FROM command_scans WHERE scanned_partitions > 0 GROUP BY CommandID;""")
num_commands, num_commands_without_scan = duckdb.execute("""
                SELECT count(DISTINCT CommandID), count(DISTINCT CommandID) FILTER (WHERE time_saved_ns IS NULL)
                FROM evals_all LEFT JOIN command_saving USING (CommandID);""").fetchone()

duckdb.execute(f"""
                CREATE TABLE result AS
                SELECT s.table_name, s.rowgroup, s.col, s.statistic, s.statistic_alias, s.size,
                       COALESCE(e.pruning_power,0) AS pruning_power, COALESCE(e.num_evaluations,0) AS num_evaluations,
                       COALESCE(e.time_saved_ns,0) AS time_saved_ns
                FROM sizes_all s LEFT JOIN (
                    SELECT statistic, table_name, rowgroup, col, countif(pruned) AS pruning_power, count(*) AS num_evaluations,
                           sum(CASE WHEN pruned THEN COALESCE(c.time_saved_ns, {avg_time_saved or 0}) ELSE 0 END) AS time_saved_ns
                    FROM evals_all LEFT JOIN command_saving c USING (CommandID)
                    GROUP BY ALL
                ) e USING (statistic, table_name, rowgroup, col)
                ORDER BY s.statistic;""")

duckdb.execute(f"COPY result TO '{OUT_FILE}';")

# ---- Coverage: which (column, statistic) choices prune a partition in which commands ----
# A query that filters on several columns skips a partition if any of its columns' statistics prunes it, so the
# savings of statistics on different columns of the same partition overlap and must not be added up. For every
# partition and command, the signature is the set of (col, statistic) that prune the partition in that command,
# as col:statistic separated by spaces (col of a multi-column statistic is e.g. 3;7). The analysis runs evaluate
# every statistic, see RowGroup::CheckZonemap and RowGroup::CheckMultiColumnStats. Commands with the same signature on a
# partition are merged into one element, weighted by the scan time they save when it is pruned; repeated runs of
# a query have the same signature, so a partition has about one element per query that some statistic prunes.
COVERAGE_FILE = os.path.join(os.path.dirname(OUT_FILE), "coverage.csv")
duckdb.execute(f"""
                COPY (
                    WITH signatures AS (
                        SELECT table_name, rowgroup, CommandID,
                               string_agg(col || ':' || statistic, ' ' ORDER BY col, statistic) AS signature
                        FROM evals_all WHERE pruned GROUP BY ALL
                    )
                    SELECT table_name, rowgroup,
                           row_number() OVER (PARTITION BY table_name, rowgroup ORDER BY signature) - 1 AS element,
                           sum(COALESCE(c.time_saved_ns, {avg_time_saved or 0})) AS time_saved_ns,
                           count(*) AS num_commands, signature
                    FROM signatures LEFT JOIN command_saving c USING (CommandID)
                    GROUP BY table_name, rowgroup, signature
                    ORDER BY table_name, rowgroup, element
                ) TO '{COVERAGE_FILE}';""")

timing = {
    # average over all commands; the assigners use the per-command time_saved_ns column of the output csv instead
    "avg_time_saved_per_pruned_partition_ns": avg_time_saved,
    "total_scan_time_ns": int(total_scan_time_ns),
    "total_scanned_partitions": int(total_scanned_partitions),
    "num_commands": num_commands,
    "num_commands_without_scan_time": num_commands_without_scan,
    "statistics": per_statistic_timing,
    # the same per multi-column statistic type (from the PAIR_ runs); statistic is the id of its type
    "multi_column_statistics": multi_column_timing,
}
with open(TIMING_OUT_FILE, "w") as f:
    json.dump(timing, f, indent=2)
