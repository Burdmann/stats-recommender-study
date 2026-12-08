#include "duckdb/util/util.hpp"

namespace duckdb {
uint64_t Util::session_id;
uint64_t Util::command_count;
thread_local uint64_t Util::stat_eval_time = 0;
thread_local bool Util::track_stat_eval_time = false;
thread_local uint64_t Util::row_scan_time = 0;
thread_local bool Util::track_row_scan_time = false;
thread_local uint64_t Util::actual_rows_scanned = 0;
thread_local bool Util::track_actual_rows_scanned = false;
thread_local uint64_t Util::filter_input_rows = 0;
thread_local bool Util::track_filter_input_rows = false;
thread_local uint64_t Util::rows_in_qualifying_partitions = 0;
thread_local bool Util::track_rows_in_qualifying_partitions = false;
thread_local vector<StatisticSizeInfo> Util::statistic_sizes;
thread_local bool Util::track_statistic_sizes = false;
bool Util::log_statistics;
std::atomic<uint64_t> Util::log_row_scan_time {0};
} // namespace duckdb
