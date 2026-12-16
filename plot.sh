plot_pair() {
  local folder="$1"
  shift
  python3 plot_time_breakdown.py "$folder" "$@"
  python3 plot_pruning.py "$folder" "$@"
}

plot_selectivity_pair() {
  local folder="$1"
  shift
  python3 plot_time_selectivity.py "$folder" "$@"
  python3 plot_pruning_selectivity.py "$folder" "$@"
}

# plot_pair experiment_results/unsorted/processed \
#   --group "point query=q1" \
#   --configuration "MIN_MAX=Min/max" \
#   --configuration "BLOOM_1=Bloom filter" \
#   --configuration "GREEDY_1=Greedy" \
#   --configuration "NULLSPACE_1=Nullspace" \
#   --configuration "OCCUPANCY_1=Occupancy" \
#   --configuration "CLUSTER_10=Min/max clusters" \
#   --configuration "BLOOM_10=Bloom filter" \
#   --configuration "GREEDY_10=Greedy" \
#   --configuration "NULLSPACE_10=Nullspace" \
#   --configuration "OCCUPANCY_10=Occupancy" \
#   --configuration "CLUSTER_50=Min/max clusters" \
#   --configuration "BLOOM_50=Bloom filter" \
#   --configuration "GREEDY_50=Greedy" \
#   --configuration "NULLSPACE_50=Nullspace" \
#   --configuration "OCCUPANCY_50=Occupancy" \
#   --configuration "CLUSTER_200=Min/max clusters" \
#   --configuration "BLOOM_200=Bloom filter" \
#   --configuration "GREEDY_200=Greedy" \
#   --configuration "NULLSPACE_200=Nullspace" \
#   --configuration "OCCUPANCY_200=Occupancy" \
#   --configuration "DICTIONARY=Dictionary"

# plot_pair experiment_results/flights/processed \
#   --group "temporal\nrange query=q1" \
#   --group "range query=q9" \
#   --group "point query\n(low NDV)=q7,q8" \
#   --group "point query\n(medium NDV)=q2,q3" \
#   --group "point query\n(high NDV)=q5,q6" \
#   --group "point queries\nmulti-column=q4,q16,q17,q19,q21" \
#   --group "open-ended\nranges=q10,q11" \
#   --group "temporal range\n+ point query=q12,q13,q14,q15,q18" \
#   --group "temporal range\n+ muliple point queries=q20" \
#   --group "unclusted range\n+ point query=q22,q23,q24" \
#   --group "range + range=q25" \
#   --group "range\n+ open-ended range=q26" \
#   --configuration "MIN_MAX=Min/max" \
#   --configuration "BLOOM_1=Bloom filter" \
#   --configuration "GREEDY_1=Greedy" \
#   --configuration "NULLSPACE_1=Nullspace" \
#   --configuration "OCCUPANCY_1=Occupancy" \
#   --configuration "CLUSTER_10=Min/max clusters" \
#   --configuration "BLOOM_10=Bloom filter" \
#   --configuration "GREEDY_10=Greedy" \
#   --configuration "NULLSPACE_10=Nullspace" \
#   --configuration "OCCUPANCY_10=Occupancy" \
#   --configuration "CLUSTER_50=Min/max clusters" \
#   --configuration "BLOOM_50=Bloom filter" \
#   --configuration "GREEDY_50=Greedy" \
#   --configuration "NULLSPACE_50=Nullspace" \
#   --configuration "OCCUPANCY_50=Occupancy" \
#   --configuration "CLUSTER_200=Min/max clusters" \
#   --configuration "BLOOM_200=Bloom filter" \
#   --configuration "GREEDY_200=Greedy" \
#   --configuration "NULLSPACE_200=Nullspace" \
#   --configuration "OCCUPANCY_200=Occupancy" \
#   --configuration "DICTIONARY=Dictionary"

plot_pair experiment_results/github/processed \
  --group "temporal\nrange query=q1,q2,q3" \
  --group "point query\n(low NDV, string)=q4,q5,q6" \
  --group "point query\n(medium NDV)=q7,q8,q9" \
  --group "point query\n(high NDV)=q10,q11,q12" \
  --group "point query\n(near-unique)=q14,q15" \
  --group "point queries\nmulti-column=q16,q17,q18,q19" \
  --group "temporal range\n+ point query=q20,q21,q22,q23" \
  --group "numeric\nrange query=q26,q27,q28" \
  --group "string queries=q29" \
  --configuration "MIN_MAX=Min/max" \
  --configuration "BLOOM_1=Bloom filter" \
  --configuration "NULLSPACE_1=Nullspace" \
  --configuration "OCCUPANCY_1=Occupancy" \
  --configuration "NGRAM_1=N-Gram" \
  --configuration "GREEDY_1=Greedy" \
  --configuration "CLUSTER_10=Min/max clusters" \
  --configuration "BLOOM_10=Bloom filter" \
  --configuration "NULLSPACE_10=Nullspace" \
  --configuration "OCCUPANCY_10=Occupancy" \
  --configuration "NGRAM_10=N-Gram" \
  --configuration "GREEDY_10=Greedy" \
  --configuration "CLUSTER_50=Min/max clusters" \
  --configuration "BLOOM_50=Bloom filter" \
  --configuration "NULLSPACE_50=Nullspace" \
  --configuration "OCCUPANCY_50=Occupancy" \
  --configuration "NGRAM_50=N-Gram" \
  --configuration "GREEDY_50=Greedy" \
  --configuration "CLUSTER_200=Min/max clusters" \
  --configuration "BLOOM_200=Bloom filter" \
  --configuration "NULLSPACE_200=Nullspace" \
  --configuration "OCCUPANCY_200=Occupancy" \
  --configuration "NGRAM_200=N-Gram" \
  --configuration "GREEDY_200=Greedy" \
  --configuration "DICTIONARY=Dictionary"

# plot_pair experiment_results/github/processed \
#   --group "string queries=q30" \
#   --configuration "MIN_MAX=Min/max" \
#   --configuration "BLOOM_1=Bloom filter" \
#   --configuration "GREEDY_1=Greedy" \
#   --configuration "NULLSPACE_1=Nullspace" \
#   --configuration "OCCUPANCY_1=Occupancy" \
#   --configuration "NGRAM_1=N-Gram" \
#   --configuration "CLUSTER_10=Min/max clusters" \
#   --configuration "BLOOM_10=Bloom filter" \
#   --configuration "GREEDY_10=Greedy" \
#   --configuration "NULLSPACE_10=Nullspace" \
#   --configuration "OCCUPANCY_10=Occupancy" \
#   --configuration "NGRAM_10=N-Gram" \
#   --configuration "CLUSTER_50=Min/max clusters" \
#   --configuration "BLOOM_50=Bloom filter" \
#   --configuration "GREEDY_50=Greedy" \
#   --configuration "NULLSPACE_50=Nullspace" \
#   --configuration "OCCUPANCY_50=Occupancy" \
#   --configuration "NGRAM_50=N-Gram" \
#   --configuration "CLUSTER_200=Min/max clusters" \
#   --configuration "BLOOM_200=Bloom filter" \
#   --configuration "GREEDY_200=Greedy" \
#   --configuration "NULLSPACE_200=Nullspace" \
#   --configuration "OCCUPANCY_200=Occupancy" \
#   --configuration "NGRAM_200=N-Gram" \
#   --configuration "DICTIONARY=Dictionary"

# plot_selectivity_pair experiment_results/flights_line_plot \
#   --group "range=q9,q10,q11" \
#   --group "range + point=q22,q23,q24" \
#   --group "range + range=q25,q26" \
#   --configuration "MIN_MAX=Min/max" \
#   --configuration "BLOOM_1=Bloom filter" \
#   --configuration "GREEDY_1=Greedy" \
#   --configuration "NULLSPACE_1=Nullspace" \
#   --configuration "OCCUPANCY_1=Occupancy" \
#   --configuration "NULLSPACE_10=Nullspace" \
#   --configuration "OCCUPANCY_10=Occupancy" \
#   --configuration "NULLSPACE_50=Nullspace" \
#   --configuration "OCCUPANCY_50=Occupancy" \
#   --configuration "NULLSPACE_200=Nullspace" \
#   --configuration "OCCUPANCY_200=Occupancy"

# plot_selectivity_pair experiment_results/github_line_plot \
#   --group "range (low NDV)=q24" \
#   --group "range (medium NDV)=q25" \
#   --group "range + point=q26,q27,q28" \
#   --configuration "MIN_MAX=Min/max" \
#   --configuration "BLOOM_1=Bloom filter" \
#   --configuration "GREEDY_1=Greedy" \
#   --configuration "NULLSPACE_1=Nullspace" \
#   --configuration "OCCUPANCY_1=Occupancy" \
#   --configuration "NULLSPACE_10=Nullspace" \
#   --configuration "OCCUPANCY_10=Occupancy" \
#   --configuration "NULLSPACE_50=Nullspace" \
#   --configuration "OCCUPANCY_50=Occupancy" \
#   --configuration "NULLSPACE_200=Nullspace" \
#   --configuration "OCCUPANCY_200=Occupancy"

plot_pair experiment_results/github_multi/processed \
  --group "actor_id & repo_id\n(hit)=q1" \
  --group "actor_id & repo_id\n(miss)=q2" \
  --group "repo_id & org_id\n(hit)=q3" \
  --group "repo_id & org_id\n(miss)=q4" \
  --group "type & actor_login\n(hit)=q5" \
  --group "type & actor_login\n(miss)=q6" \
  --configuration "SINGLE_BLOOM_1=Single" \
  --configuration "MULTI_BLOOM_1=Pair" \
  --configuration "BOTH_BLOOM_1=Single + pair"

plot_pair experiment_results/correlation/processed \
  --group "uncorrelated\n(hit)=q1" \
  --group "uncorrelated\n(miss)=q2" \
  --group "local correlation\n(hit)=q3" \
  --group "local correlation\n(miss)=q4" \
  --group "perfect correlation\n(hit)=q5" \
  --group "perfect correlation\n(miss)=q6" \
  --configuration "SINGLE_BLOOM_50=Single" \
  --configuration "MULTI_BLOOM_50=Pair" \
  --configuration "BOTH_HALF_BLOOM_50=Pair 50% + single 25% each" \
  --configuration "BOTH_THIRD_BLOOM_50=Pair + single, 33% each" \
  --color "SINGLE_BLOOM_50=#CA0000" \
  --color "MULTI_BLOOM_50=#c5b0d5" \
  --color "BOTH_HALF_BLOOM_50=#ff7f0e" \
  --color "BOTH_THIRD_BLOOM_50=#bcbd22"

plot_pair experiment_results/correlation_budget100/processed \
  --group "uncorrelated\n(hit)=q1" \
  --group "uncorrelated\n(miss)=q2" \
  --group "local correlation\n(hit)=q3" \
  --group "local correlation\n(miss)=q4" \
  --group "perfect correlation\n(hit)=q5" \
  --group "perfect correlation\n(miss)=q6" \
  --configuration "SINGLE_BLOOM_25=Single" \
  --configuration "MULTI_BLOOM_25=Pair" \
  --configuration "BOTH_HALF_BLOOM_25=Pair 50% + single 25% each" \
  --configuration "BOTH_THIRD_BLOOM_25=Pair + single, 33% each" \
  --color "SINGLE_BLOOM_25=#CA0000" \
  --color "MULTI_BLOOM_25=#c5b0d5" \
  --color "BOTH_HALF_BLOOM_25=#ff7f0e" \
  --color "BOTH_THIRD_BLOOM_25=#bcbd22"

plot_pair experiment_results/correlation_4cases_budget200/processed \
  --group "uncorrelated\n(hit)=q1" \
  --group "uncorrelated\n(miss)=q2" \
  --group "local correlation\n(hit)=q3" \
  --group "local correlation\n(miss)=q4" \
  --group "half correlation\n(hit)=q5" \
  --group "half correlation\n(miss)=q6" \
  --group "perfect correlation\n(hit)=q7" \
  --group "perfect correlation\n(miss)=q8" \
  --configuration "SINGLE_BLOOM_50=Single" \
  --configuration "MULTI_BLOOM_50=Pair" \
  --configuration "BOTH_HALF_BLOOM_50=Pair 50% + single 25% each" \
  --configuration "BOTH_THIRD_BLOOM_50=Pair + single, 33% each" \
  --color "SINGLE_BLOOM_50=#CA0000" \
  --color "MULTI_BLOOM_50=#c5b0d5" \
  --color "BOTH_HALF_BLOOM_50=#ff7f0e" \
  --color "BOTH_THIRD_BLOOM_50=#bcbd22"

plot_pair experiment_results/correlation_4cases_budget100/processed \
  --group "uncorrelated\n(hit)=q1" \
  --group "uncorrelated\n(miss)=q2" \
  --group "local correlation\n(hit)=q3" \
  --group "local correlation\n(miss)=q4" \
  --group "half correlation\n(hit)=q5" \
  --group "half correlation\n(miss)=q6" \
  --group "perfect correlation\n(hit)=q7" \
  --group "perfect correlation\n(miss)=q8" \
  --configuration "SINGLE_BLOOM_25=Single" \
  --configuration "MULTI_BLOOM_25=Pair" \
  --configuration "BOTH_HALF_BLOOM_25=Pair 50% + single 25% each" \
  --configuration "BOTH_THIRD_BLOOM_25=Pair + single, 33% each" \
  --color "SINGLE_BLOOM_25=#CA0000" \
  --color "MULTI_BLOOM_25=#c5b0d5" \
  --color "BOTH_HALF_BLOOM_25=#ff7f0e" \
  --color "BOTH_THIRD_BLOOM_25=#bcbd22"

python3 plot_correlation_cardinality.py experiment_results/correlation_cardinality

plot_pair experiment_results/github_correlation_perfect_actor_id/processed \
  --group "uncorrelated\norg_id & payload_size\n(shuffled, hit)=q1" \
  --group "uncorrelated\n(miss)=q2" \
  --group "local\npayload_number & org_id\n(hit)=q3" \
  --group "local\n(miss)=q4" \
  --group "half\norg_id & payload_size\n(hit)=q5" \
  --group "half\n(miss)=q6" \
  --group "near-perfect\nactor_id & payload_repository_id\n(hit)=q7" \
  --group "near-perfect\n(miss)=q8" \
  --configuration "SINGLE_BLOOM_50=Single" \
  --configuration "MULTI_BLOOM_50=Pair" \
  --configuration "BOTH_HALF_BLOOM_50=Pair 50% + single 25% each" \
  --color "SINGLE_BLOOM_50=#CA0000" \
  --color "MULTI_BLOOM_50=#c5b0d5" \
  --color "BOTH_HALF_BLOOM_50=#ff7f0e"

plot_pair experiment_results/github_correlation_50x/processed \
  --group "uncorrelated\norg_id & payload_size\n(shuffled, hit)=q1" \
  --group "uncorrelated\n(miss)=q2" \
  --group "local\npayload_number & org_id\n(hit)=q3" \
  --group "local\n(miss)=q4" \
  --group "half\norg_id & payload_size\n(hit)=q5" \
  --group "half\n(miss)=q6" \
  --group "near-perfect\norg_id &\npayload_repository_id\n(hit)=q7" \
  --group "near-perfect\n(miss)=q8" \
  --configuration "SINGLE_BLOOM_50=Single" \
  --configuration "MULTI_BLOOM_50=Pair" \
  --configuration "BOTH_HALF_BLOOM_50=Pair 50% + single 25% each" \
  --color "SINGLE_BLOOM_50=#CA0000" \
  --color "MULTI_BLOOM_50=#c5b0d5" \
  --color "BOTH_HALF_BLOOM_50=#ff7f0e"

plot_pair experiment_results/github_correlation_25x/processed \
  --group "uncorrelated\norg_id & payload_size\n(shuffled, hit)=q1" \
  --group "uncorrelated\n(miss)=q2" \
  --group "local\npayload_number & org_id\n(hit)=q3" \
  --group "local\n(miss)=q4" \
  --group "half\norg_id & payload_size\n(hit)=q5" \
  --group "half\n(miss)=q6" \
  --group "near-perfect\norg_id &\npayload_repository_id\n(hit)=q7" \
  --group "near-perfect\n(miss)=q8" \
  --configuration "SINGLE_BLOOM_25=Single" \
  --configuration "MULTI_BLOOM_25=Pair" \
  --configuration "BOTH_HALF_BLOOM_25=Pair 50% + single 25% each" \
  --color "SINGLE_BLOOM_25=#CA0000" \
  --color "MULTI_BLOOM_25=#c5b0d5" \
  --color "BOTH_HALF_BLOOM_25=#ff7f0e"

# 16 words per pair: small enough that each configuration wins some queries
plot_pair experiment_results/github_correlation_4x/processed \
  --group "uncorrelated\norg_id & payload_size\n(shuffled, hit)=q1" \
  --group "uncorrelated\n(miss)=q2" \
  --group "local\npayload_number & org_id\n(hit)=q3" \
  --group "local\n(miss)=q4" \
  --group "half\norg_id & payload_size\n(hit)=q5" \
  --group "half\n(miss)=q6" \
  --group "near-perfect\norg_id &\npayload_repository_id\n(hit)=q7" \
  --group "near-perfect\n(miss)=q8" \
  --configuration "SINGLE_BLOOM_4=Single" \
  --configuration "MULTI_BLOOM_4=Pair" \
  --configuration "BOTH_HALF_BLOOM_4=Pair 50% + single 25% each" \
  --color "SINGLE_BLOOM_4=#CA0000" \
  --color "MULTI_BLOOM_4=#c5b0d5" \
  --color "BOTH_HALF_BLOOM_4=#ff7f0e"

# greedy with the time-based cost model vs the old cost function (pruning power per byte)
plot_pair experiment_results/github_pruning_greedy/processed \
  --group "temporal\nrange query=q1,q2,q3" \
  --group "point query\n(low NDV, string)=q4,q5,q6" \
  --group "point query\n(medium NDV)=q7,q8,q9" \
  --group "point query\n(high NDV)=q10,q11,q12" \
  --group "point query\n(near-unique)=q14,q15" \
  --group "point queries\nmulti-column=q16,q17,q18,q19" \
  --group "temporal range\n+ point query=q20,q21,q22,q23" \
  --group "numeric\nrange query=q26,q27,q28" \
  --group "string queries=q29" \
  --configuration "GREEDY_1=Greedy (time model)" \
  --configuration "GREEDY_PRUNING_1=Greedy (pruning per byte)" \
  --color "GREEDY_PRUNING_1=#7BC67E" \
  --configuration "GREEDY_10=Greedy (time model)" \
  --configuration "GREEDY_PRUNING_10=Greedy (pruning per byte)" \
  --color "GREEDY_PRUNING_10=#7BC67E" \
  --configuration "GREEDY_50=Greedy (time model)" \
  --configuration "GREEDY_PRUNING_50=Greedy (pruning per byte)" \
  --color "GREEDY_PRUNING_50=#7BC67E" \
  --configuration "GREEDY_200=Greedy (time model)" \
  --configuration "GREEDY_PRUNING_200=Greedy (pruning per byte)" \
  --color "GREEDY_PRUNING_200=#7BC67E"

# full github experiment with the coverage-aware greedy assigners (one session)
plot_pair experiment_results/github_full/processed \
  --group "temporal\nrange query=q1,q2,q3" \
  --group "point query\n(low NDV, string)=q4,q5,q6" \
  --group "point query\n(medium NDV)=q7,q8,q9" \
  --group "point query\n(high NDV)=q10,q11,q12" \
  --group "point query\n(near-unique)=q14,q15" \
  --group "point queries\nmulti-column=q16,q17,q18,q19" \
  --group "temporal range\n+ point query=q20,q21,q22,q23" \
  --group "numeric\nrange query=q26,q27,q28" \
  --group "string queries=q29" \
  --configuration "MIN_MAX=Min/max" \
  --configuration "BLOOM_1=Bloom filter" \
  --configuration "NULLSPACE_1=Nullspace" \
  --configuration "OCCUPANCY_1=Occupancy" \
  --configuration "NGRAM_1=N-Gram" \
  --configuration "GREEDY_1=Greedy" \
  --configuration "CLUSTER_10=Min/max clusters" \
  --configuration "BLOOM_10=Bloom filter" \
  --configuration "NULLSPACE_10=Nullspace" \
  --configuration "OCCUPANCY_10=Occupancy" \
  --configuration "NGRAM_10=N-Gram" \
  --configuration "GREEDY_10=Greedy" \
  --configuration "CLUSTER_50=Min/max clusters" \
  --configuration "BLOOM_50=Bloom filter" \
  --configuration "NULLSPACE_50=Nullspace" \
  --configuration "OCCUPANCY_50=Occupancy" \
  --configuration "NGRAM_50=N-Gram" \
  --configuration "GREEDY_50=Greedy" \
  --configuration "CLUSTER_200=Min/max clusters" \
  --configuration "BLOOM_200=Bloom filter" \
  --configuration "NULLSPACE_200=Nullspace" \
  --configuration "OCCUPANCY_200=Occupancy" \
  --configuration "NGRAM_200=N-Gram" \
  --configuration "GREEDY_200=Greedy" \
  --configuration "DICTIONARY=Dictionary"

# coverage-aware greedy: time model vs pruning per byte
plot_pair experiment_results/github_full/processed \
  --group "temporal\nrange query=q1,q2,q3" \
  --group "point query\n(low NDV, string)=q4,q5,q6" \
  --group "point query\n(medium NDV)=q7,q8,q9" \
  --group "point query\n(high NDV)=q10,q11,q12" \
  --group "point query\n(near-unique)=q14,q15" \
  --group "point queries\nmulti-column=q16,q17,q18,q19" \
  --group "temporal range\n+ point query=q20,q21,q22,q23" \
  --group "numeric\nrange query=q26,q27,q28" \
  --group "string queries=q29" \
  --configuration "GREEDY_1=Greedy (time model)" \
  --configuration "GREEDY_PRUNING_1=Greedy (pruning per byte)" \
  --color "GREEDY_PRUNING_1=#7BC67E" \
  --configuration "GREEDY_10=Greedy (time model)" \
  --configuration "GREEDY_PRUNING_10=Greedy (pruning per byte)" \
  --color "GREEDY_PRUNING_10=#7BC67E" \
  --configuration "GREEDY_50=Greedy (time model)" \
  --configuration "GREEDY_PRUNING_50=Greedy (pruning per byte)" \
  --color "GREEDY_PRUNING_50=#7BC67E" \
  --configuration "GREEDY_200=Greedy (time model)" \
  --configuration "GREEDY_PRUNING_200=Greedy (pruning per byte)" \
  --color "GREEDY_PRUNING_200=#7BC67E" \
  --output-dir experiment_results/github_full/processed/greedy_comparison
