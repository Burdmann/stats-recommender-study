# ...

This is the source code used in the paper "...", submitted to ...

## Structure

The `duckdb/` folder contains the full source code of duckdb, along with changes made to facilitate the use of richer column statistics alongside min/max indexes.

The `experiments/` folder contains the scripts and SQL workloads used to run experiments that evaluate pruning and query-time performance of DuckDB using the additional statistics. `archive/` holds older workloads and tools that are no longer part of the experiments.

## Additions made to DuckDB

For a full list of changes, see the bottom of the page

Two further statistics come close to the space lower bound of approximate membership (see [pruning_codec.hpp](./duckdb/src/include/duckdb/storage/statistics/additional/pruning_codec.hpp)), using the same space as the Bloom filters:

- `NullspaceAdditionalStats` (point queries): keys are hashed into buckets; per bucket it stores nonzero vectors `v` with `a(x) . v = 0` over GF(2)/GF(3) for every key `x`, and prunes a query `q` if `a(q) . v != 0`. A non-member passes a GF(2) layer with probability 1/2 at 1 bit per key, and a GF(3) layer with probability 1/3 at log2(3) bits per key.
- `OccupancyAdditionalStats` (range and point queries): the occupied cells of an equal-width grid over the values, Golomb-coded, with the finest cell width that fits. A range is pruned if all cells it touches are empty.

## Compiling Source-code

Navigate to the duckdb folder and run `make`, the binary can subsequently be found as `duckdb/build/release/duckdb`

## Running the binary

...

<!-- ## Generating Datasets

To generate datasets, the bash script `experiments/generators/generate_datasets.sh` can be used. This script first generates an unsorted dataset with 1,000,000,000 rows and 2 columns, each of which has type unsigned 64-bit int. It then generates the sorted dataset, which is sorted by the first column, using the unsorted one. After that, it uses the sorted dataset to generate the outlier dataset. And finally, it uses the sorted dataset to generate 4 datasets with varying cardinalities of the second column (cardinalities of 100, 1,000, 10,000, 100,000). -->

## Running Experiments

Every script runs from the repository root: the workloads read their data through paths relative to it (`gha/`, `flights/`, `correlation/`, `unsorted.csv`), and the runners use `./duckdb/build/release/duckdb` and create `test.db` and `profiler/` in the working directory. Results go to `experiment_results/<name>/`, plots included.

- `experiments/run_experiments.sh`, `run_correlation.sh`, `run_multi_column.sh`: the experiment runners; `plot.sh` replots earlier runs
- `experiments/analysis/`: the statistics analysis (`analyser.sh`, which writes `final.csv`, `timing.json`, `coverage.csv` and `final.png` into its output folder) and the processing of the profiler output
- `experiments/assigners/`: the greedy assigners that choose statistics per row group under a byte budget
- `experiments/generators/`: data, workload and lakehouse generators
- `experiments/plotting/`: the plotting scripts
- `experiments/sql/`: the workloads, with the query groups for the plots in the `.groups` file next to each
- `experiments/statistics/`: hand-written statistic configurations (`-statistic-file`) of the multi-column experiments

```
./experiments/run_experiments.sh experiments/sql/sql_queries_github.sql experiment_results/github 1 30 100 267680 2057312 10011232 39838432
```

### Lakehouse setup (Parquet in object storage, statistics in memory)

The data lives as Parquet files in storage (a local folder or S3/MinIO through the built-in httpfs extension), and the statistics of every (file, row group) are built once into the memory of the DuckDB process by `SELECT * FROM build_parquet_statistics('<glob>')`. Later `read_parquet` scans of those files prune row groups with them, exactly as for DuckDB tables (same statistic types, `-statistic`/`-statistic-file` mappings, logs and profiler metrics, multi-column statistics included); the file path takes the place of the table name. `SET parquet_builtin_pruning = false` turns off Parquet's own pruning (string min/max, Parquet bloom filters), so only the custom statistics prune.

```
# MinIO credentials, once (DuckDB loads persistent secrets in every session)
./duckdb/build/release/duckdb -c "CREATE PERSISTENT SECRET minio (TYPE s3, KEY_ID '...', SECRET '...', ENDPOINT 'localhost:9000', URL_STYLE 'path', USE_SSL false)"
python3 experiments/generators/generate_lakehouse.py experiments/sql/sql_queries_github.sql s3://lakehouse experiments/sql/sql_queries_github_lakehouse.sql
./duckdb/build/release/duckdb -f experiments/sql/sql_queries_github_lakehouse_data.sql && rm sql_queries_github_lakehouse_load.db
./experiments/run_experiments.sh experiments/sql/sql_queries_github_lakehouse.sql experiment_results/github_lakehouse 1 30 100 267680 2057312 10011232 39838432
```

## Full list of changed files

TODO: expand list

Changes have been made to the following files:

- [Makefile](./duckdb/Makefile)
- [CMakeLists.txt](./duckdb/CMakeLists.txt)
- [physical_batch_insert.cpp](./duckdb/src/execution/operator/persistent/physical_batch_insert.cpp)
- [physical_insert.cpp](./duckdb/src/execution/operator/persistent/physical_insert.cpp)
- [physical_operator.cpp](./duckdb/src/execution/physical_operator.cpp)
- [physical_batch_insert.hpp](./duckdb/src/include/duckdb/execution/operator/persistent/physical_batch_insert.hpp)
- [physical_insert.hpp](./duckdb/src/include/duckdb/execution/operator/persistent/physical_insert.hpp)
- [physical_operator.hpp](./duckdb/src/include/duckdb/execution/physical_operator.hpp)
- [data_table.hpp](./duckdb/src/include/duckdb/storage/data_table.hpp)
- [base_statistics.hpp](./duckdb/src/include/duckdb/storage/statistics/base_statistics.hpp)
- [column_data.hpp](./duckdb/src/include/duckdb/storage/table/column_data.hpp)
- [row_group.hpp](./duckdb/src/include/duckdb/storage/table/row_group.hpp)
- [local_storage.hpp](./duckdb/src/include/duckdb/transaction/local_storage.hpp)
- [constant_filter.cpp](./duckdb/src/planner/filter/constant_filter.cpp)
- [data_table.cpp](./duckdb/src/storage/data_table.cpp)
- [local_storage.cpp](./duckdb/src/storage/local_storage.cpp)
- [base_statistics.cpp](./duckdb/src/storage/statistics/base_statistics.cpp)
- [column_data.cpp](./duckdb/src/storage/table/column_data.cpp)
- [row_group.cpp](./duckdb/src/storage/table/row_group.cpp)
- [standard_column_data.cpp](./duckdb/src/storage/table/standard_column_data.cpp)
- [parquet_reader.cpp](./duckdb/extension/parquet/parquet_reader.cpp), [parquet_reader.hpp](./duckdb/extension/parquet/include/parquet_reader.hpp), [parquet_extension.cpp](./duckdb/extension/parquet/parquet_extension.cpp) (in-memory statistics of Parquet files)

The following files have been added:

- [additional_stats.hpp](./duckdb/src/include/duckdb/storage/statistics/additional/additional_stats.hpp)
- [additional_stats_util.hpp](./duckdb/src/include/duckdb/storage/statistics/additional/additional_stats_util.hpp)
- [bloom_additional_stats.hpp](./duckdb/src/include/duckdb/storage/statistics/additional/bloom_additional_stats.hpp)
- [cluster_additional_stats.hpp](./duckdb/src/include/duckdb/storage/statistics/additional/cluster_additional_stats.hpp)
- [dictionary_additional_stats.hpp](./duckdb/src/include/duckdb/storage/statistics/additional/dictionary_additional_stats.hpp)
- [empty_additional_stats.hpp](./duckdb/src/include/duckdb/storage/statistics/additional/empty_additional_stats.hpp)
- [util.hpp](./duckdb/src/include/duckdb/util/util.hpp)
- [util.cpp](./duckdb/src/util/util.cpp)
- [file_statistics.hpp](./duckdb/src/include/duckdb/storage/statistics/additional/file_statistics.hpp)
- [file_statistics.cpp](./duckdb/src/storage/statistics/additional/file_statistics.cpp)
- [parquet_build_statistics.cpp](./duckdb/extension/parquet/parquet_build_statistics.cpp)
