#!/bin/bash
# Greedy assigners with the old cost function (pruning power per byte), next to an
# existing run_experiments.sh run that used the time-based cost model.
# Reuses that run's analysis (final.csv) and its logs for every other configuration,
# so only the 8 greedy runs are new.
#
# ./run_pruning_greedy.sh sql_queries_github.sql experiment_results/github experiment_results/github_pruning_greedy 1 30 100 267680 2057312 10011232 39838432

sql_file=$1
base=$2      # existing run_experiments.sh folder (analysis + logs)
folder=$3    # output folder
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
        python3 assigners/greedy_simple_pruning.py "$base/analysis/final.csv" "$folder/${scale}x/assignment_simple.csv" "${sizes[$index]}"
        python3 assigners/greedy_pruning.py "$base/analysis/final.csv" "$folder/${scale}x/assignment.csv" "${sizes[$index]}"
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
        run_adaptive $folder/${scale}x/assignment_simple.csv "${scale}x/greedy_simple_pruning"
        run_adaptive $folder/${scale}x/assignment.csv "${scale}x/greedy_pruning"
done

args=()
for scale in "${scales[@]}"; do
        if [ "$scale" = 1 ]; then cluster=MIN_MAX; else cluster=CLUSTER_$scale; fi
        args+=(
                $cluster "$base/log/${scale}x/cluster/profiler"
                BLOOM_$scale "$base/log/${scale}x/bloom/profiler"
                GREEDY_SIMPLE_$scale "$base/log/${scale}x/greedy_simple/profiler"
                GREEDY_$scale "$base/log/${scale}x/greedy/profiler"
                GREEDY_SIMPLE_PRUNING_$scale "$folder/log/${scale}x/greedy_simple_pruning/profiler"
                GREEDY_PRUNING_$scale "$folder/log/${scale}x/greedy_pruning/profiler"
        )
done
python3 data_processor_profiler.py "$num_tables" "$num_queries" "$num_iterations" "${args[@]}"

for f in pruning scan_cardinality contributing_rows total_time stats_eval_time size; do
        mv $f.csv $folder/processed/
done
echo "[$(date +%H:%M:%S)] Done: results in $folder/processed"
