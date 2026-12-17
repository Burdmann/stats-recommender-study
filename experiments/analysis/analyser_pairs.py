"""Candidate column pairs for multi-column (pair) statistics, and the statistic files of the pair analysis runs.

A pair statistic is a candidate where the workload can use it: a pair bloom filter answers only an equality on
both of its columns (MultiColumnConstraint collects no IN lists, and a bloom filter cannot answer a range). So the
candidates are the column pairs of a table that some query constrains with col = constant in its top-level AND,
taken from the queries' syntax trees (json_serialize_sql). The analysis runs then measure what each candidate
prunes, and the assigners decide where it is worth its space.

Writes <out_dir>/pairs_<statistic>.csv for every statistic id given: every candidate pair on every row group,
with that statistic. The row groups of a table are those in the log of an analysis run (any -statistic run of the
same queries, e.g. 0.log). Prints the candidates. Writes no files if there is no candidate.

Lakehouse workloads (generate_lakehouse.py) query views `CREATE VIEW t AS SELECT * FROM read_parquet('<glob>')`: a
partition is then (file, row group), so the candidates of a view are written for every file of the view, with the
file path as table name and the file's column indexes, both from the FILE_SCHEMA events of the log.

Usage: analyser_pairs.py <sql_file> <analysis.log> <out_dir> <statistic> [<statistic> ...]
"""
import fnmatch
import itertools
import json
import os
import re
import sys

import duckdb

sql_file, log_file, out_dir = sys.argv[1:4]
statistics = [int(s) for s in sys.argv[4:]]

with open(sql_file) as f:
    sql = f.read()
con = duckdb.connect()


def statements(text):
    """The parsed statements of text, or [] if DuckDB cannot parse it."""
    parsed = json.loads(con.execute("SELECT json_serialize_sql(?)", [text]).fetchone()[0])
    return [] if parsed.get("error") else parsed["statements"]


# column indexes of every table, from the CREATE TABLE statements (in the order of the table's columns)
columns = {}
for create in re.findall(r"CREATE\s+TABLE\s+[^;]*;", sql, re.IGNORECASE):
    con.execute(create)  # in memory, to let DuckDB parse the column definitions
for (table_name,) in con.execute("SELECT table_name FROM duckdb_tables()").fetchall():
    info = con.execute(f"SELECT cid, name FROM pragma_table_info('{table_name}')").fetchall()
    columns[table_name.lower()] = {name.lower(): cid for cid, name in info}

# lakehouse: views over Parquet files, whose files and columns are in the FILE_SCHEMA events of the log
file_schemas = {}  # file path (case kept) -> {column name: index}
for table_id, file_columns in con.execute(f"""SELECT Data->>'table_id', CAST(Data->'columns' AS VARCHAR[])
                                             FROM read_csv('{log_file}', max_line_size=100000000)
                                             WHERE Type = 'FILE_SCHEMA'""").fetchall():
    file_schemas[table_id] = {name.lower(): index for index, name in enumerate(file_columns)}
view_files = {}  # view -> [file path]
for view, glob in re.findall(r"CREATE\s+VIEW\s+(\w+)\s+AS\s+SELECT\s+\*\s+FROM\s+read_parquet\s*\(\s*'([^']+)'\s*\)",
                             sql, re.IGNORECASE):
    files = sorted(path for path in file_schemas if fnmatch.fnmatchcase(path, glob))
    if not files:
        print(f"view {view}: no FILE_SCHEMA event in {log_file} for a file matching {glob}")
        continue
    view_files[view.lower()] = files
    columns[view.lower()] = file_schemas[files[0]]


def equality_columns(condition):
    """Columns that the top-level AND of a WHERE clause compares to a constant with =."""
    if condition is None:
        return set()
    if condition["type"] == "CONJUNCTION_AND":
        return set().union(*(equality_columns(child) for child in condition["children"]))
    if condition["type"] == "COMPARE_EQUAL":
        sides = (condition["left"]["class"], condition["right"]["class"])
        if sorted(sides) == ["COLUMN_REF", "CONSTANT"]:
            column = condition["left"] if sides[0] == "COLUMN_REF" else condition["right"]
            return {column["column_names"][-1].lower()}
    return set()


candidates = {}  # (table, (col, col)) -> number of queries
for line in sql.split(";"):
    if not re.match(r"\s*SELECT\b", line, re.IGNORECASE) or not re.search(r"\bWHERE\b", line, re.IGNORECASE):
        continue
    for statement in statements(line + ";"):
        node = statement["node"]
        table = node.get("from_table") or {}
        if table.get("type") != "BASE_TABLE" or table["table_name"].lower() not in columns:
            continue  # only single-table queries on a table (or view over Parquet files) of the file
        table_columns = columns[table["table_name"].lower()]
        equal = sorted(table_columns[c] for c in equality_columns(node.get("where_clause")) if c in table_columns)
        for pair in itertools.combinations(equal, 2):
            key = (table["table_name"].lower(), pair)
            candidates[key] = candidates.get(key, 0) + 1

if not candidates:
    print("no candidate column pairs")
    sys.exit(0)

log = con.execute(f"""SELECT DISTINCT Data->>'table_id' AS table_name, CAST(Data->'rowgroup' AS INT) AS rowgroup
                      FROM read_csv('{log_file}', max_line_size=100000000)
                      WHERE Type = 'END_INITIALISE_ADDITIONAL_STATS' ORDER BY ALL""").fetchall()
row_groups = {}  # table name as logged (a file path for a view) -> row groups
for table_name, rowgroup in log:
    row_groups.setdefault(table_name, []).append(rowgroup)
logged_tables = {name.lower(): name for name in row_groups}


def partitions(table_name, pair):
    """(logged table name, column indexes) of every partition owner of a candidate: the table, or every file of
    a view (with the file's own indexes of the two columns)."""
    if table_name in view_files:
        names = {index: name for name, index in columns[table_name].items()}
        result = []
        for path in view_files[table_name]:
            file_columns = file_schemas[path]
            if names[pair[0]] in file_columns and names[pair[1]] in file_columns:
                result.append((path, tuple(sorted((file_columns[names[pair[0]]], file_columns[names[pair[1]]])))))
        return result
    return [(logged_tables.get(table_name, table_name), pair)]


os.makedirs(out_dir, exist_ok=True)
for statistic in statistics:
    with open(os.path.join(out_dir, f"pairs_{statistic}.csv"), "w") as out:
        out.write("table_name,rowgroup,col,statistic\n")
        for (table_name, pair), _ in sorted(candidates.items()):
            for owner, (a, b) in partitions(table_name, pair):
                for rowgroup in row_groups.get(owner, []):
                    out.write(f"{owner},{rowgroup},{a};{b},{statistic}\n")
names = {table: {index: name for name, index in cols.items()} for table, cols in columns.items()}
for (table_name, (a, b)), count in sorted(candidates.items()):
    owners = partitions(table_name, (a, b))
    print(f"candidate pair {table_name}: {names[table_name][a]} ({a}) & {names[table_name][b]} ({b}), {count} queries, "
          f"{sum(len(row_groups.get(owner, [])) for owner, _ in owners)} row groups"
          + (f" in {len(owners)} files" if table_name in view_files else ""))
