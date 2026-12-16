#!/bin/bash
# Multi-column bloom filter experiment on synthetic data: uncorrelated, locally correlated and
# perfectly correlated column pairs with equal cardinality.
# Generate the inputs first with: python3 generate_correlation.py
# Usage: ./run_correlation.sh [output folder] [budget]
#   budget: words of bloom filter per queried column pair, one of the BUDGETS in generate_correlation.py
# For the github variant (python3 query_gen/github_correlation_gen.py):
#   SQL_FILE=sql_queries_github_correlation.sql STATS_DIR=github_correlation ./run_correlation.sh <folder> [budget]
sql_file=${SQL_FILE:-sql_queries_correlation.sql}
folder=${1:-experiment_results/correlation}
bin_dir="./duckdb/build/release"
stats=${STATS_DIR:-correlation}/budget_${2:-200}
# configuration names end in the size scale of run_experiments.sh: words per column / 2 (1x = BLOOM_TINY, 50x = BLOOM_MEDIUM)
scale=$(( ${2:-200} / 4 ))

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
# a budget can lack a configuration (no 5-word bloom for thirds of 16 words): run only the files that exist
configs=()
for config in single_bloom multi_bloom both_half_bloom both_third_bloom; do
        if [ -f "$stats/$config.csv" ]; then
                configs+=("$config")
                run "$bin_dir/duckdb -statistic-file $stats/$config.csv -f $sql_file" $config
        else
                progress "Skipping $config: no $stats/$config.csv"
        fi
done

progress "Summary"
SQL_FILE=$sql_file python3 multi_column/summary.py $folder/log none "${configs[@]}" | tee $folder/summary.txt

progress "Processing profiler output"
mkdir -p $folder/processed
profiler_args=(NONE_$scale "$folder/log/none/profiler")
for config in "${configs[@]}"; do
        profiler_args+=("${config^^}_$scale" "$folder/log/$config/profiler")
done
python3 data_processor_profiler.py 1 $(grep -c "^-- q" $sql_file) 50 "${profiler_args[@]}"
mv pruning.csv scan_cardinality.csv contributing_rows.csv total_time.csv stats_eval_time.csv size.csv $folder/processed/
progress "Plotting (plot_experiment.py, query groups from ${sql_file%.sql}.groups)"
python3 plot_experiment.py $folder $sql_file
progress "Done: results and plots in $folder/processed"
