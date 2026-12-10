//===----------------------------------------------------------------------===//
//                         DuckDB
//
// duckdb/util/util.hpp
//
//
//===----------------------------------------------------------------------===//

#pragma once
#include "duckdb/common/types.hpp"
// #include <ctime>
#include <atomic>
#include <chrono>

namespace duckdb {
struct StatisticSizeInfo {
	idx_t partition_index;
	idx_t column_index;
	idx_t size_bytes;
	//! For a multi-column statistic: all its columns, e.g. "3;7" (column_index is the first of them). Empty otherwise.
	std::string columns;
};

class Util {
public:
	static uint64_t session_id;
	static uint64_t command_count;
	static thread_local uint64_t stat_eval_time;
	static thread_local bool track_stat_eval_time;
	static thread_local uint64_t row_scan_time;
	static thread_local bool track_row_scan_time;
	static thread_local uint64_t actual_rows_scanned;
	static thread_local bool track_actual_rows_scanned;
	static thread_local uint64_t filter_input_rows;
	static thread_local bool track_filter_input_rows;
	static thread_local uint64_t rows_in_qualifying_partitions;
	static thread_local bool track_rows_in_qualifying_partitions;
	static thread_local vector<StatisticSizeInfo> statistic_sizes;
	static thread_local bool track_statistic_sizes;

	static bool log_statistics;
	//! Row scan time (ns) summed over all threads; only accumulated while log_statistics is set
	static std::atomic<uint64_t> log_row_scan_time;

	static inline uint64_t GetTime() {
		auto duration = std::chrono::steady_clock::now().time_since_epoch();
		return std::chrono::duration_cast<std::chrono::microseconds>(duration).count();
	}

	static inline uint64_t GetTimeNano() {
		auto duration = std::chrono::steady_clock::now().time_since_epoch();
		return std::chrono::duration_cast<std::chrono::nanoseconds>(duration).count();
	}
};

//! Scope guard that adds the elapsed wall time (ns) of its scope to
//! - Util::row_scan_time (thread-local, read by the profiler) if track_row_scan_time is set, and
//! - Util::log_row_scan_time (process-wide, read by the shell's statistics log) if log_statistics is set.
//! The flags are sampled when the guard is created.
struct RowScanTimer {
	RowScanTimer()
	    : track_profiler(Util::track_row_scan_time), track_log(Util::log_statistics),
	      start(track_profiler || track_log ? Util::GetTimeNano() : 0) {
	}
	~RowScanTimer() {
		if (!track_profiler && !track_log) {
			return;
		}
		auto elapsed = Util::GetTimeNano() - start;
		if (track_profiler) {
			Util::row_scan_time += elapsed;
		}
		if (track_log) {
			Util::log_row_scan_time.fetch_add(elapsed, std::memory_order_relaxed);
		}
	}
	RowScanTimer(const RowScanTimer &) = delete;
	RowScanTimer &operator=(const RowScanTimer &) = delete;

private:
	const bool track_profiler;
	const bool track_log;
	const uint64_t start;
};

} // namespace duckdb
