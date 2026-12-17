# Archive

Workloads and tools that are no longer part of the experiments, kept to document how they were made.
Paths inside the scripts are those of the repository root before the move, so they do not run from here as is.

- NYC yellow taxi 2024: `download_nyc_taxis.sh`, `query_gen/nyc_taxi_*`, `sql_queries_yellow_tripdata_2024*.sql`
- Chicago taxi: `chicago_taxi/`, `query_gen/chicago_taxi_gen_queries.sh`, `sql_queries_chicago_taxi.sql`
- SSB (flattened): `ssb_flat/`, `query_gen/ssb_gen_queries.sh`, `sql_queries_ssb_flat*.sql`
- Synthetic combined and outlier datasets: `generate_datasets_recommender.sh`, `generate_combined.py`,
  `sql_queries_combined.sql`, `sql_queries_outliers.sql` (the generators for unsorted, sorted and outlier data
  are still in the root, used by `generate_datasets.sh`)
- N-gram exploration on github `payload_ref`: `ngram_analyser.py`, `payload_ref.csv`, `payload_ref_queries.csv`
- `table_analyser.py`: NDV, inversion rate and NULL count per column of `tbl` in `test.db`
