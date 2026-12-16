#!/bin/bash
# Greedy assigners (assigners/greedy.py, greedy_simple.py, greedy_pruning.py) on an analysis in
# <folder>/analysis, next to an existing run_experiments.sh run. Reuses that run's logs for min/max, the bloom
# filter and its greedy runs (as GREEDY_PREV / GREEDY_SIMPLE_PREV), so only the 12 new greedy runs are
# executed. Only the analysis runs (-log-statistics) depend on the analysis-mode changes in DuckDB, so the
# reused runs stay comparable. With PRUNING_BASE set to a run_pruning_greedy.sh folder, its pruning-per-byte
# greedy runs are included as GREEDY_PRUNING_PREV.
#
# ./analyser.sh experiment_results/github_coverage/analysis sql_queries_github.sql
# PRUNING_BASE=experiment_results/github_pruning_greedy \
# ./run_greedy.sh sql_queries_github.sql experiment_results/github experiment_results/github_coverage 1 30 100 267680 2057312 10011232 39838432

sql_file=$1
base=$2      # existing run_experiments.sh folder
folder=$3    # output folder, with the analysis in $folder/analysis
num_tables=$4
num_queries=$5
num_iterations=$6
sizes=("$7" "$8" "$9" "${10}")
scales=(1 10 50 200)
bin_dir="./duckdb/build/release"

set -e
mkdir -p $folder/processed
for index in "${!scales[@]}"; do
        scale=${scales[$index]}
        mkdir -p $folder/${scale}x
        python3 assigners/greedy_simple.py "$folder/analysis/final.csv" "$folder/${scale}x/assignment_simple.csv" "${sizes[$index]}" "$folder/analysis/timing.json"
        python3 assigners/greedy.py "$folder/analysis/final.csv" "$folder/${scale}x/assignment.csv" "${sizes[$index]}" "$folder/analysis/timing.json"
        python3 assigners/greedy_pruning.py "$folder/analysis/final.csv" "$folder/${scale}x/assignment_pruning.csv" "${sizes[$index]}"
done
set +e

run_adaptive() {
        echo "[$(date +%H:%M:%S)] $2"
        rm -f test.db
        rm -rf profiler
        mkdir -p profiler/tables
        # query results must be identical to every other configuration
        $bin_dir/duckdb -statistic-file $1 -f $sql_file > results.txt
        rm -rf $folder/log/$2
        mkdir -p $folder/log/$2
        mv profiler $folder/log/$2
        mv results.txt $folder/log/$2/results.txt
        rm -f test.db
}

# warm-up, results discarded
rm -f test.db
mkdir -p profiler
$bin_dir/duckdb -statistic 9 -f $sql_file > /dev/null
rm -f test.db
rm -rf profiler

for scale in "${scales[@]}"; do
        run_adaptive $folder/${scale}x/assignment_simple.csv "${scale}x/greedy_simple"
        run_adaptive $folder/${scale}x/assignment.csv "${scale}x/greedy"
        run_adaptive $folder/${scale}x/assignment_pruning.csv "${scale}x/greedy_pruning"
done

args=()
for scale in "${scales[@]}"; do
        if [ "$scale" = 1 ]; then cluster=MIN_MAX; else cluster=CLUSTER_$scale; fi
        args+=(
                $cluster "$base/log/${scale}x/cluster/profiler"
                BLOOM_$scale "$base/log/${scale}x/bloom/profiler"
                GREEDY_SIMPLE_PREV_$scale "$base/log/${scale}x/greedy_simple/profiler"
                GREEDY_PREV_$scale "$base/log/${scale}x/greedy/profiler"
                GREEDY_SIMPLE_$scale "$folder/log/${scale}x/greedy_simple/profiler"
                GREEDY_$scale "$folder/log/${scale}x/greedy/profiler"
                GREEDY_PRUNING_$scale "$folder/log/${scale}x/greedy_pruning/profiler"
        )
        if [ -n "$PRUNING_BASE" ]; then
                args+=(GREEDY_PRUNING_PREV_$scale "$PRUNING_BASE/log/${scale}x/greedy_pruning/profiler")
        fi
done
python3 data_processor_profiler.py "$num_tables" "$num_queries" "$num_iterations" "${args[@]}"

for f in pruning scan_cardinality contributing_rows total_time stats_eval_time size; do
        mv $f.csv $folder/processed/
done
echo "[$(date +%H:%M:%S)] Done: results in $folder/processed"
