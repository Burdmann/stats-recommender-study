bin_dir="./duckdb/build/release"
out_dir=$1
file=$2

# ---------------------------- EXAMPLES ---------------------------------
# ./experiments/analysis/analyser.sh experiment_results/github/analysis experiments/sql/sql_queries_github.sql
# Pairs only, reusing the single-column logs (0.log ... 21.log) of an earlier analysis of the same queries and data:
# SINGLE_LOGS_DIR=experiment_results/github_coverage/analysis ./experiments/analysis/analyser.sh experiment_results/github_pairs/analysis experiments/sql/sql_queries_github.sql
# -----------------------------------------------------------------------

mkdir -p $out_dir
# SINGLE_LOGS_DIR=<folder> skips the 22 single-column runs and reads their logs from that folder instead (they are
# not copied). Only the pair runs below depend on the multi-column logging in DuckDB, so earlier logs stay valid as
# long as they were made with every filter evaluated in analysis runs (RowGroup::CheckZonemap, 28af1fa6).
if [ -n "$SINGLE_LOGS_DIR" ]; then
    single_dir=$SINGLE_LOGS_DIR
    for i in $(seq 0 21); do
        if [ ! -s $single_dir/$i.log ]; then
            echo "SINGLE_LOGS_DIR: $single_dir/$i.log is missing or empty" >&2
            exit 1
        fi
    done
    echo "reusing the single-column logs in $single_dir"
else
    single_dir=$out_dir
    for i in $(seq 0 21);
    do
        echo $i
        mkdir -p profiler/tables
        cat experiments/analysis/template.csv > $out_dir/$i.log
        $bin_dir/duckdb -statistic $i -log-statistics -f $file 2>> $out_dir/$i.log
        rm -f test.db
        rm -r profiler
    done
fi

# Pair statistics: the 4 bloom filter sizes on the column pairs that some query filters on with = on both columns
# (see analyser_pairs.py), every other column without a statistic. Each run is named PAIR_<name of the bloom
# filter's single-column run>, from which it takes its statistic id.
pair_statistics=(9 5 6 7)
pair_names=(BLOOM_TINY BLOOM_SMALL BLOOM_MEDIUM BLOOM_LARGE)
pair_args=()
rm -rf $out_dir/pairs
python3 experiments/analysis/analyser_pairs.py $file $single_dir/0.log $out_dir/pairs "${pair_statistics[@]}"
for index in "${!pair_statistics[@]}"; do
    i=${pair_statistics[$index]}
    if [ ! -f $out_dir/pairs/pairs_$i.csv ]; then
        continue  # no candidate pairs
    fi
    echo "pairs $i"
    mkdir -p profiler/tables
    cat experiments/analysis/template.csv > $out_dir/pair_$i.log
    $bin_dir/duckdb -statistic-file $out_dir/pairs/pairs_$i.csv -log-statistics -f $file 2>> $out_dir/pair_$i.log
    rm -f test.db
    rm -r profiler
    pair_args+=("PAIR_${pair_names[$index]}" $out_dir/pair_$i.log)
done

python3 experiments/analysis/analyser_processor.py $out_dir/final.csv $out_dir/timing.json \
	"NONE" $single_dir/0.log \
	"MIN_MAX" $single_dir/1.log \
	"CLUSTER_SMALL" $single_dir/2.log \
	"CLUSTER_MEDIUM" $single_dir/3.log \
	"CLUSTER_LARGE" $single_dir/4.log \
	"BLOOM_SMALL" $single_dir/5.log \
	"BLOOM_MEDIUM" $single_dir/6.log \
	"BLOOM_LARGE" $single_dir/7.log \
	"DICTIONARY" $single_dir/8.log \
	"BLOOM_TINY" $single_dir/9.log \
	"NULLSPACE_TINY" $single_dir/10.log \
	"NULLSPACE_SMALL" $single_dir/11.log \
	"NULLSPACE_MEDIUM" $single_dir/12.log \
	"NULLSPACE_LARGE" $single_dir/13.log \
	"OCCUPANCY_TINY" $single_dir/14.log \
	"OCCUPANCY_SMALL" $single_dir/15.log \
	"OCCUPANCY_MEDIUM" $single_dir/16.log \
	"OCCUPANCY_LARGE" $single_dir/17.log \
	"NGRAM_TINY" $single_dir/18.log \
	"NGRAM_SMALL" $single_dir/19.log \
	"NGRAM_MEDIUM" $single_dir/20.log \
	"NGRAM_LARGE" $single_dir/21.log \
	"${pair_args[@]}"
rm -f test.db
python3 experiments/plotting/analyser_scatter_plotter.py $out_dir/final.csv $out_dir/final.png