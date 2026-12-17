#!/bin/bash
# Multi-column bloom filter experiment on the github data.
# Generate the inputs first with: python3 experiments/generators/github_multi_gen.py
# Usage: ./experiments/run_multi_column.sh [output folder]
sql_file=experiments/sql/sql_queries_github_multi.sql
folder=${1:-experiment_results/github_multi}
bin_dir="./duckdb/build/release"
stats=experiments/statistics/multi_column

script_start=$SECONDS
progress() {
        local elapsed=$((SECONDS - script_start))
        printf '[%s | +%dh%02dm] %s\n' "$(date +%H:%M:%S)" $((elapsed / 3600)) $((elapsed % 3600 / 60)) "$1"
}

run() {
        local run_start=$SECONDS
        progress "Run: $2"
        rm -f test.db
        rm -rf profiler
        mkdir -p profiler/tables
        $1 > results.txt
        rm -rf $folder/log/$2
        mkdir -p $folder/log/$2
        mv profiler $folder/log/$2
        mv results.txt $folder/log/$2/results.txt
        rm -f test.db
        progress "Run: $2 finished in $((SECONDS - run_start))s"
}

run "$bin_dir/duckdb -statistic 0 -f $sql_file" none
run "$bin_dir/duckdb -statistic-file $stats/single_bloom.csv -f $sql_file" single_bloom
run "$bin_dir/duckdb -statistic-file $stats/multi_bloom.csv -f $sql_file" multi_bloom
run "$bin_dir/duckdb -statistic-file $stats/both_bloom.csv -f $sql_file" both_bloom

progress "Summary"
python3 experiments/analysis/multi_column_summary.py $folder/log none single_bloom multi_bloom both_bloom | tee $folder/summary.txt

progress "Processing profiler output"
mkdir -p $folder/processed
python3 experiments/analysis/data_processor_profiler.py 1 6 50 \
        NONE_1 "$folder/log/none/profiler" \
        SINGLE_BLOOM_1 "$folder/log/single_bloom/profiler" \
        MULTI_BLOOM_1 "$folder/log/multi_bloom/profiler" \
        BOTH_BLOOM_1 "$folder/log/both_bloom/profiler"
mv pruning.csv scan_cardinality.csv contributing_rows.csv total_time.csv stats_eval_time.csv size.csv $folder/processed/
progress "Plotting (plot_experiment.py, query groups from ${sql_file%.sql}.groups)"
python3 experiments/plotting/plot_experiment.py $folder $sql_file
progress "Done: results and plots in $folder/processed"
