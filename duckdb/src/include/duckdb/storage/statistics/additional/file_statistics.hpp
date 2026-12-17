//===----------------------------------------------------------------------===//
//                         DuckDB
//
// duckdb/storage/statistics/additional/file_statistics.hpp
//
//===----------------------------------------------------------------------===//

#pragma once

#include "duckdb/common/common.hpp"
#include "duckdb/common/enums/filter_propagate_result.hpp"
#include "duckdb/common/mutex.hpp"
#include "duckdb/common/types.hpp"
#include "duckdb/storage/statistics/additional/multi_column_stats.hpp"
#include "duckdb/storage/statistics/additional/stats_set.hpp"
#include "duckdb/storage/statistics/base_statistics.hpp"

#include <string>
#include <unordered_map>
#include <vector>

namespace duckdb {

class DataChunk;
class TableFilter;

//! The additional statistics of one row group of an external data file (e.g. a Parquet file in object storage),
//! kept in the memory of the compute node. They play the role of the statistics a DuckDB row group carries: a
//! partition is (file, row group), and its columns are the file's top-level columns.
struct FileRowGroupStatistics {
	idx_t row_count = 0;
	//! File column index -> statistics with the additional statistics in additional_stats. The min/max of these
	//! statistics are unknown: like for DuckDB tables, only the additional statistics (and NULL counts) prune.
	std::unordered_map<idx_t, unique_ptr<BaseStatistics>> columns;
	std::vector<MultiColumnStatistic> multi_column;
};

//! Process-wide registry of the statistics of external data files, built by build_parquet_statistics. Entries live
//! until Clear (or the end of the process), so returned pointers stay valid while queries run.
class FileStatistics {
public:
	//! The statistics of a row group of a file, or nullptr if none were built
	static FileRowGroupStatistics *Get(const std::string &file, idx_t rowgroup);
	static void Set(const std::string &file, idx_t rowgroup, unique_ptr<FileRowGroupStatistics> statistics);
	static void Clear();

	//! Checks a filter on one column against its statistics, like RowGroup::CheckZonemap does for a DuckDB row
	//! group: the filter's own check, and a range query when the filter has both a lower and an upper bound
	//! (ColumnData::RangeFilterPrunes). The result is the one that is logged.
	static FilterPropagateResult CheckColumn(const TableFilter &filter, BaseStatistics &stats);
	//! Checks the multi-column statistics of a row group against the filters of a scan, given per file column.
	//! While logging statistics every statistic is evaluated and logged (if it can prune); otherwise the check stops
	//! at the first one that prunes.
	static FilterPropagateResult CheckMultiColumn(const std::string &file, idx_t rowgroup,
	                                              const FileRowGroupStatistics &statistics,
	                                              const std::unordered_map<idx_t, MultiColumnConstraint> &constraints);

private:
	static mutex lock;
	static std::unordered_map<std::string, std::unordered_map<idx_t, unique_ptr<FileRowGroupStatistics>>> files;
};

//! Collects the values of one row group of a file, chunk by chunk, and builds its statistics. The statistic of
//! each (file, row group, column) is chosen as for DuckDB tables: the -statistic-file mapping (with the file path as
//! table name), otherwise the default type. Multi-column statistics come from the same mapping.
class FileRowGroupStatisticsBuilder {
public:
	//! types: the types of the file's top-level columns, in file order (the chunks passed to Append have them)
	FileRowGroupStatisticsBuilder(std::string file, idx_t rowgroup, vector<LogicalType> types,
	                              STATISTIC_TYPE default_type);
	~FileRowGroupStatisticsBuilder();

	void Append(DataChunk &chunk);
	//! Builds the statistics, logs them (END_INITIALISE_ADDITIONAL_STATS / END_INITIALISE_MULTI_COLUMN_STATS),
	//! tracks their sizes for the profiler, and registers them in FileStatistics. Returns their total size in bytes.
	idx_t Finish();

	//! Logs the column names of a file (FILE_SCHEMA), so the analysis can map query columns to file columns
	static void LogSchema(const std::string &file, const vector<string> &names);

	struct ColumnValues;

private:
	std::string file;
	idx_t rowgroup;
	vector<LogicalType> types;
	STATISTIC_TYPE default_type;
	idx_t row_count = 0;
	vector<unique_ptr<ColumnValues>> columns;
	//! Multi-column keys, if the mapping has multi-column statistics for this row group
	unique_ptr<MultiColumnStatsState> multi_column;
	const std::vector<std::vector<unsigned int>> *multi_column_sets = nullptr;
};

} // namespace duckdb
