sql_file=$1
folder=$2
num_tables=$3
num_queries=$4
num_iterations=$5
size1=$6
size2=$7
size3=$8
size4=$9
bin_dir="./duckdb/build/release"

# ---------------------------- EXAMPLES ---------------------------------
# ./experiments/run_experiments.sh experiments/sql/sql_queries_flights.sql experiment_results/flights 1 26 100 2999340 23252580 113266980 450820980
# ./experiments/run_experiments.sh experiments/sql/sql_queries_flights_line_plot.sql experiment_results/flights_line_plot 1 32 100 2999340 23252580 113266980 450820980
# ./experiments/run_experiments.sh experiments/sql/sql_queries_github.sql experiment_results/github 1 30 100 267680 2057312 10011232 39838432
# ./experiments/run_experiments.sh experiments/sql/sql_queries_github_line_plot.sql experiment_results/github_line_plot 1 20 100 267680 2057312 10011232 39838432
# ./experiments/run_experiments.sh experiments/sql/sql_queries_unsorted.sql experiment_results/unsorted 1 1 1000 585984 4101888 19728128 78326528
# -----------------------------------------------------------------------

mkdir -p $folder/1x
mkdir -p $folder/10x
mkdir -p $folder/50x
mkdir -p $folder/200x
mkdir -p $folder/processed

# progress output: phases, and a counter with timing for every configuration run
total_runs=33
run_count=0
script_start=$SECONDS
progress() {
        local elapsed=$((SECONDS - script_start))
        printf '[%s | +%dh%02dm] %s\n' "$(date +%H:%M:%S)" $((elapsed / 3600)) $((elapsed % 3600 / 60)) "$1"
}

# ANALYSIS_DIR=<folder> reuses an existing analysis (final.csv, timing.json, coverage.csv) of the same queries
# and data instead of running analyser.sh again. SINGLE_LOGS_DIR=<folder> instead runs analyser.sh with only the
# pair runs, reusing the single-column logs of an earlier analysis (see analyser.sh)
if [ -n "$ANALYSIS_DIR" ]; then
        progress "Reusing the analysis in $ANALYSIS_DIR"
        mkdir -p $folder/analysis
        cp "$ANALYSIS_DIR/final.csv" "$ANALYSIS_DIR/timing.json" "$ANALYSIS_DIR/coverage.csv" $folder/analysis/ || exit 1
else
        progress "Analysing statistics (analyser.sh)"
        rm -f test.db
        ./experiments/analysis/analyser.sh $folder/analysis $sql_file
fi

scales=(1 10 50 200)
sizes=("$size1" "$size2" "$size3" "$size4")
progress "Computing greedy assignments"
for index in "${!scales[@]}"; do
        scale=${scales[$index]}
        size=${sizes[$index]}
        python3 experiments/assigners/greedy_simple.py "$folder/analysis/final.csv" "$folder/${scale}x/assignment_simple.csv" "$size" "$folder/analysis/timing.json"
        python3 experiments/assigners/greedy.py "$folder/analysis/final.csv" "$folder/${scale}x/assignment.csv" "$size" "$folder/analysis/timing.json"
        python3 experiments/assigners/greedy_pruning.py "$folder/analysis/final.csv" "$folder/${scale}x/assignment_pruning.csv" "$size"
done

run_inner() {
        run_count=$((run_count + 1))
        local run_start=$SECONDS
        progress "Run $run_count/$total_runs: $2"
        mkdir -p profiler/tables
        # query results go to results.txt; they must be identical for every configuration
        $1 > results.txt
        rm -r $folder/log/$2
        mkdir -p $folder/log/$2
        mv profiler $folder/log/$2
        mv results.txt $folder/log/$2/results.txt
        rm -f test.db
        progress "Run $run_count/$total_runs: $2 finished in $((SECONDS - run_start))s"
}

run_adaptive() {
        run_inner "$bin_dir/duckdb -statistic-file $1 -f $sql_file" $2
}
run() {
        run_inner "$bin_dir/duckdb -statistic $1 -f $sql_file" $2
}

# # this is just to avoid a cold run, the data from this run is thrown away
progress "Warm-up run (results discarded)"
mkdir profiler
$bin_dir/duckdb -statistic 9 -f $sql_file
rm -f test.db
rm -r profiler


run 1 "1x/cluster"
run 9 "1x/bloom"
run 10 "1x/nullspace"
run 14 "1x/occupancy"
run 18 "1x/ngram"
run_adaptive $folder/1x/assignment_simple.csv "1x/greedy_simple"
run_adaptive $folder/1x/assignment.csv "1x/greedy"
run_adaptive $folder/1x/assignment_pruning.csv "1x/greedy_pruning"

run 2 "10x/cluster"
run 5 "10x/bloom"
run 11 "10x/nullspace"
run 15 "10x/occupancy"
run 19 "10x/ngram"
run_adaptive $folder/10x/assignment_simple.csv "10x/greedy_simple"
run_adaptive $folder/10x/assignment.csv "10x/greedy"
run_adaptive $folder/10x/assignment_pruning.csv "10x/greedy_pruning"

run 3 "50x/cluster"
run 6 "50x/bloom"
run 12 "50x/nullspace"
run 16 "50x/occupancy"
run 20 "50x/ngram"
run_adaptive $folder/50x/assignment_simple.csv "50x/greedy_simple"
run_adaptive $folder/50x/assignment.csv "50x/greedy"
run_adaptive $folder/50x/assignment_pruning.csv "50x/greedy_pruning"

run 4 "200x/cluster"
run 7 "200x/bloom"
run 13 "200x/nullspace"
run 17 "200x/occupancy"
run 21 "200x/ngram"
run_adaptive $folder/200x/assignment_simple.csv "200x/greedy_simple"
run_adaptive $folder/200x/assignment.csv "200x/greedy"
run_adaptive $folder/200x/assignment_pruning.csv "200x/greedy_pruning"

run 8 "dictionary/dictionary"

progress "Processing profiler output"
python3 experiments/analysis/data_processor_profiler.py \
        "$num_tables" "$num_queries" "$num_iterations" \
        MIN_MAX "$folder/log/1x/cluster/profiler" \
        BLOOM_1 "$folder/log/1x/bloom/profiler" \
        NULLSPACE_1 "$folder/log/1x/nullspace/profiler" \
        OCCUPANCY_1 "$folder/log/1x/occupancy/profiler" \
        NGRAM_1  "$folder/log/1x/ngram/profiler" \
        GREEDY_SIMPLE_1 "$folder/log/1x/greedy_simple/profiler" \
        GREEDY_1 "$folder/log/1x/greedy/profiler" \
        GREEDY_PRUNING_1 "$folder/log/1x/greedy_pruning/profiler" \
        CLUSTER_10 "$folder/log/10x/cluster/profiler" \
        BLOOM_10 "$folder/log/10x/bloom/profiler" \
        NULLSPACE_10 "$folder/log/10x/nullspace/profiler" \
        OCCUPANCY_10 "$folder/log/10x/occupancy/profiler" \
        NGRAM_10  "$folder/log/10x/ngram/profiler" \
        GREEDY_SIMPLE_10 "$folder/log/10x/greedy_simple/profiler" \
        GREEDY_10 "$folder/log/10x/greedy/profiler" \
        GREEDY_PRUNING_10 "$folder/log/10x/greedy_pruning/profiler" \
        CLUSTER_50 "$folder/log/50x/cluster/profiler" \
        BLOOM_50 "$folder/log/50x/bloom/profiler" \
        NULLSPACE_50 "$folder/log/50x/nullspace/profiler" \
        OCCUPANCY_50 "$folder/log/50x/occupancy/profiler" \
        NGRAM_50  "$folder/log/50x/ngram/profiler" \
        GREEDY_SIMPLE_50 "$folder/log/50x/greedy_simple/profiler" \
        GREEDY_50 "$folder/log/50x/greedy/profiler" \
        GREEDY_PRUNING_50 "$folder/log/50x/greedy_pruning/profiler" \
        CLUSTER_200 "$folder/log/200x/cluster/profiler" \
        BLOOM_200 "$folder/log/200x/bloom/profiler" \
        NULLSPACE_200 "$folder/log/200x/nullspace/profiler" \
        OCCUPANCY_200 "$folder/log/200x/occupancy/profiler" \
        NGRAM_200  "$folder/log/200x/ngram/profiler" \
        GREEDY_SIMPLE_200 "$folder/log/200x/greedy_simple/profiler" \
        GREEDY_200 "$folder/log/200x/greedy/profiler" \
        GREEDY_PRUNING_200 "$folder/log/200x/greedy_pruning/profiler" \
        DICTIONARY "$folder/log/dictionary/dictionary/profiler"

mv pruning.csv $folder/processed/
mv scan_cardinality.csv $folder/processed/
mv contributing_rows.csv $folder/processed/
mv total_time.csv $folder/processed/
mv stats_eval_time.csv $folder/processed/
mv size.csv $folder/processed/
progress "Plotting (plot_experiment.py, query groups from ${sql_file%.sql}.groups)"
python3 experiments/plotting/plot_experiment.py $folder $sql_file
progress "Done: results and plots in $folder/processed"
# mv ingestion.csv $folder/processed/