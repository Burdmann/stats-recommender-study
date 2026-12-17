"""Turns a workload for DuckDB tables into a lakehouse workload: the data as Parquet files in (object) storage, read
with read_parquet, and the statistics built once into the memory of the compute node (build_parquet_statistics).

Writes two SQL files:
  <out>.sql       the workload: one view per table over its Parquet files, the statistics build (profiled to
                  profiler/tables/<table>.json, like the load of the native workload), then the same queries. Runs
                  with run_experiments.sh and analyser.sh like any other workload.
  <out>_data.sql  writes the Parquet files once, from the same CSV files as the native workload. Run it with the
                  DuckDB shell before the first run: ./duckdb/build/release/duckdb -f <out>_data.sql (it loads
                  the CSV files into a scratch database <out>_load.db first, which can be deleted afterwards)
and copies <native>.groups to <out>.groups if there is one (for plot_experiment.py).

The Parquet row groups hold the rows of the native row groups (ROW_GROUP_SIZE of the native ATTACH, rows in CSV
order), so per-row-group results are comparable with the native workload. A partition is (file, row group), and the
file path takes the place of the table name in the logs, the statistic mappings and the assignments.

<data_uri> is a local folder or an object storage URI such as s3://lakehouse/github. For MinIO, store the credentials
once in a persistent secret (DuckDB loads it in every later session, so the generated SQL contains none):
  CREATE PERSISTENT SECRET minio (TYPE s3, KEY_ID '...', SECRET '...', ENDPOINT 'localhost:9000',
                                  URL_STYLE 'path', USE_SSL false);

Usage: generate_lakehouse.py <native.sql> <data_uri> <out.sql> [--row-groups-per-file N] [--builtin-pruning]
                             [--threads N]
  --row-groups-per-file N  split each table into files of N row groups (default: one file per table)
  --builtin-pruning        keep Parquet's own pruning (string min/max, Parquet bloom filters) on; by default only the
                           in-memory statistics prune, as only the custom statistics prune DuckDB tables in this fork
  --threads N              threads for the queries (default: those of the native workload's queries, i.e. its last
                           SET threads; 1 if it has none). The Parquet files are
                           always written with one thread and the statistics build is single-threaded, so the
                           partitions do not depend on it. With more threads, the scan time the analysis logs for
                           the time model is summed over threads, not wall time: analyse and run with the same N.

Example:
  python3 experiments/generators/generate_lakehouse.py experiments/sql/sql_queries_github.sql s3://lakehouse \
      experiments/sql/sql_queries_github_lakehouse.sql
  (the files of table github go to s3://lakehouse/github/)
"""
import argparse
import os
import re
import shutil

parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument("native_sql")
parser.add_argument("data_uri")
parser.add_argument("out_sql")
parser.add_argument("--row-groups-per-file", type=int, default=0)
parser.add_argument("--builtin-pruning", action="store_true")
parser.add_argument("--threads", type=int)
args = parser.parse_args()
if args.threads is not None and args.threads < 1:
    parser.error("--threads must be at least 1")


def split_statements(text):
    """The statements of a SQL script (with their text as written), split at semicolons outside quotes/comments."""
    result, current, i, quote = [], [], 0, None
    while i < len(text):
        c = text[i]
        if quote:
            current.append(c)
            if c == quote:
                quote = None
        elif c in "'\"":
            quote = c
            current.append(c)
        elif text.startswith("--", i):
            end = text.find("\n", i)
            end = len(text) if end < 0 else end
            current.append(text[i:end])
            i = end
            continue
        elif c == ";":
            statement = "".join(current).strip()
            if statement:
                result.append(statement)
            current = []
        else:
            current.append(c)
        i += 1
    if "".join(current).strip():
        result.append("".join(current).strip())
    return result


def without_comments(statement):
    return re.sub(r"--[^\n]*", "", statement).strip()


with open(args.native_sql) as f:
    statements = split_statements(f.read())

row_group_size = None
creates = []  # (table, statement)
loads = []  # COPY <table> FROM ... statements
last_load = -1
for index, statement in enumerate(statements):
    code = without_comments(statement)
    attach = re.match(r"ATTACH\b.*\bROW_GROUP_SIZE\s+(\d+)", code, re.IGNORECASE | re.DOTALL)
    if attach:
        row_group_size = int(attach.group(1))
    create = re.match(r"CREATE\s+TABLE\s+(?:IF\s+NOT\s+EXISTS\s+)?([\w.\"]+)", code, re.IGNORECASE)
    if create:
        creates.append((create.group(1).strip('"').split(".")[-1], code))
    if re.match(r"(COPY\s+[\w.\"]+\s+FROM|INSERT\s+INTO)\b", code, re.IGNORECASE):
        loads.append(code)
        last_load = index
# the native workloads load with one thread and may switch to more for the queries: its last SET threads
query_threads = 1
for statement in statements:
    threads = re.match(r"SET\s+threads\s*(?:TO|=)\s*(\d+)\s*$", without_comments(statement), re.IGNORECASE)
    if threads:
        query_threads = int(threads.group(1))
if args.threads is None:
    args.threads = query_threads
if not creates or last_load < 0:
    raise SystemExit(f"{args.native_sql}: found no CREATE TABLE and COPY ... FROM / INSERT INTO statements")
if row_group_size is None:
    raise SystemExit(f"{args.native_sql}: found no ATTACH ... (ROW_GROUP_SIZE n); the Parquet row groups must match")

uri = args.data_uri.rstrip("/")
if "://" not in uri:
    # a local folder: COPY TO does not create the folders of a single output file
    for table, _ in creates:
        os.makedirs(f"{uri}/{table}", exist_ok=True)


def table_glob(table):
    return f"{uri}/{table}/*.parquet"


# ---- data: the same load as the native workload, into a scratch database, then COPY TO Parquet
out_base = args.out_sql[:-4] if args.out_sql.endswith(".sql") else args.out_sql
data_sql = f"{out_base}_data.sql"
scratch_db = os.path.basename(out_base) + "_load.db"
with open(data_sql, "w") as out:
    out.write(f"-- Writes the Parquet files of {args.out_sql} (generated by generate_lakehouse.py from {args.native_sql}).\n")
    out.write("-- One thread and insertion order preserved: the row groups get the rows of the native row groups.\n")
    out.write("SET threads TO 1;\nSET preserve_insertion_order = true;\n")
    out.write(f"ATTACH '{scratch_db}' AS lakehouse_load;\nUSE lakehouse_load;\n")
    for table, create in creates:
        out.write(f"DROP TABLE IF EXISTS {table};\n")  # left over from an interrupted run
        out.write(create + ";\n")
    for load in loads:
        out.write(load + ";\n")
    for table, _ in creates:
        if args.row_groups_per_file:
            out.write(f"COPY {table} TO '{uri}/{table}' (FORMAT parquet, ROW_GROUP_SIZE {row_group_size}, "
                      f"ROW_GROUPS_PER_FILE {args.row_groups_per_file}, FILENAME_PATTERN '{table}_{{i}}', "
                      f"OVERWRITE_OR_IGNORE);\n")
        else:
            out.write(f"COPY {table} TO '{uri}/{table}/{table}.parquet' (FORMAT parquet, "
                      f"ROW_GROUP_SIZE {row_group_size});\n")
    out.write("-- check: every row group but the last of a file has ROW_GROUP_SIZE rows\n")
    for table, _ in creates:
        out.write(f"SELECT '{table}' AS table_name, count(DISTINCT file_name) AS files, count(*) AS row_groups, "
                  f"count(*) FILTER (WHERE row_group_num_rows <> {row_group_size}) AS short_row_groups, "
                  f"sum(row_group_num_rows) AS rows "
                  f"FROM (SELECT DISTINCT file_name, row_group_id, row_group_num_rows "
                  f"FROM parquet_metadata('{table_glob(table)}'));\n")
    out.write("USE memory;\nDETACH lakehouse_load;\n")

# ---- workload: views, statistics build, then the queries as they are
with open(args.out_sql, "w") as out:
    out.write(f"-- Lakehouse version of {args.native_sql} (generated by generate_lakehouse.py); data: {uri}\n")
    out.write(f"-- Write the data first: ./duckdb/build/release/duckdb -f {data_sql}\n")
    out.write(f"SET threads TO {args.threads};\n")
    out.write("-- every query reads the files from storage: no caching of file contents or metadata between queries\n")
    out.write("SET enable_external_file_cache = false;\nSET parquet_metadata_cache = false;\n")
    out.write(f"SET parquet_builtin_pruning = {'true' if args.builtin_pruning else 'false'};\n")
    for table, _ in creates:
        out.write(f"CREATE VIEW {table} AS SELECT * FROM read_parquet('{table_glob(table)}');\n")
    out.write("PRAGMA enable_profiling='json';\n")
    for table, _ in creates:
        out.write(f"PRAGMA profiling_output='profiler/tables/{table}.json';\n")
        out.write("PRAGMA custom_profiling_settings = '{\"STATISTICS_SIZE\": \"true\",\"EXTRA_INFO\": \"true\"}';\n")
        # its output (statistics bytes per file) depends on the configuration: keep it out of the query results,
        # which must be identical for every configuration (the sizes are in the profile)
        out.write(".output /dev/null\n")
        out.write(f"SELECT * FROM build_parquet_statistics('{table_glob(table)}');\n")
        out.write(".output\n")
        out.write("RESET custom_profiling_settings;\n")
    for statement in statements[last_load + 1:]:
        if re.match(r"(RESET\s+custom_profiling_settings|PRAGMA\s+profiling_output\s*=\s*'profiler/tables/)",
                    without_comments(statement), re.IGNORECASE):
            continue  # belongs to the native load
        if re.match(r"SET\s+threads\b", without_comments(statement), re.IGNORECASE):
            continue  # the thread count is set at the top (--threads)
        drop = re.match(r"DROP\s+TABLE\s+(IF\s+EXISTS\s+)?([\w\"]+)\s*$", without_comments(statement), re.IGNORECASE)
        if drop and drop.group(2).strip('"').lower() in {t.lower() for t, _ in creates}:
            # the tables are views now (an error message would also end up in the statistics log)
            statement = f"DROP VIEW {drop.group(1) or ''}{drop.group(2)}"
        out.write(statement + ";\n")

native_groups = args.native_sql[:-4] + ".groups"
if os.path.exists(native_groups):
    shutil.copyfile(native_groups, out_base + ".groups")
print(f"wrote {args.out_sql} and {data_sql}" + (f" and {out_base}.groups" if os.path.exists(native_groups) else ""))
print(f"tables: {', '.join(t for t, _ in creates)}; row group size {row_group_size}; data under {uri}; "
      f"queries with {args.threads} threads")
print(f"write the data with: ./duckdb/build/release/duckdb -f {data_sql} && rm {scratch_db}")
