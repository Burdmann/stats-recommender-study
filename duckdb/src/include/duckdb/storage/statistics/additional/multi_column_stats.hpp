//===----------------------------------------------------------------------===//
//                         DuckDB
//
// duckdb/storage/statistics/additional/multi_column_stats.hpp
//
//
//===----------------------------------------------------------------------===//

#pragma once

#include "duckdb/common/common.hpp"
#include "duckdb/common/enums/filter_propagate_result.hpp"
#include "duckdb/common/mutex.hpp"
#include "duckdb/common/types.hpp"
#include "duckdb/common/types/value.hpp"
#include "duckdb/storage/statistics/additional/stats_set.hpp"

#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace duckdb {
class DataChunk;
class TableFilter;
struct UnifiedVectorFormat;

//! Combines the values of several columns into one byte string whose byte-wise (memcmp) order is the lexicographic
//! order of the column values. Fixed-size types use DuckDB's radix encoding; strings escape 0x00 as 0x00 0xFF and end
//! with 0x00 0x00, so no encoded value is a prefix of another. Multi-column statistics are the existing
//! AdditionalStats<std::string> built over these keys.
class MultiColumnKey {
public:
	//! Whether values of this physical type can be part of a key
	static bool SupportsType(PhysicalType type);
	//! Appends the encoding of the (valid) value at `index` (already resolved through the selection vector)
	static void Encode(const UnifiedVectorFormat &format, PhysicalType type, idx_t index, std::string &key);
	//! Appends the encoding of a (non-NULL) constant
	static void Encode(const Value &value, std::string &key);
	//! The smallest string greater than every string starting with `prefix`. False if there is none.
	static bool PrefixSuccessor(const std::string &prefix, std::string &result);
};

//! The constraints a scan puts on one column, collected from its pushed-down filters (all ANDed)
struct MultiColumnConstraint {
	//! Whether the filters reject NULLs (any constant comparison does)
	bool rejects_null = false;
	bool has_equal = false;
	Value equal;
	bool has_lower = false;
	Value lower;
	bool has_upper = false;
	Value upper;

	//! Adds the constant comparisons in `filter` (also inside AND conjunctions) on a column of `column_type`.
	//! Other filters are ignored, which is conservative.
	void Collect(const TableFilter &filter, const LogicalType &column_type);
};

//! Keys collected for one column list during appends
struct MultiColumnPendingKeys {
	std::vector<std::string> keys;
	//! Per column: whether a row was left out of the keys because of a NULL in this column
	std::vector<bool> has_null;
};

struct MultiColumnStatistic {
	std::vector<unsigned int> columns;
	AdditionalStats<std::string> *stats;
	//! Per column: whether a row was left out of the keys because of a NULL in this column
	std::vector<bool> has_null;
};

//! Multi-column statistics of one row group
class MultiColumnStatsState {
public:
	mutex lock;
	//! Keys collected during appends, per column list, until the statistics are built
	std::map<std::vector<unsigned int>, MultiColumnPendingKeys> pending_keys;
	std::vector<MultiColumnStatistic> statistics;
	//! Whether the statistics were built (InitStats was called)
	bool built = false;
	//! Set when rows are appended after the statistics were built: they no longer describe the row group
	bool invalidated = false;

	//! Collects the keys of the first `count` rows of `chunk` for every column list in `column_sets`.
	//! Rows with a NULL in any of the columns are left out, and the columns that were NULL are remembered.
	void AppendKeys(const std::vector<std::vector<unsigned int>> &column_sets, DataChunk &chunk, idx_t count);

	//! Checks a statistic against the constraints of the scan. The key order allows pruning on equalities on a prefix
	//! of the columns, optionally followed by a range on the next column. A statistic is only used if the filters
	//! reject every row that was left out of its keys, i.e. reject NULLs on every column where a NULL was seen.
	static FilterPropagateResult Check(const MultiColumnStatistic &statistic,
	                                   const std::unordered_map<idx_t, MultiColumnConstraint> &constraints);
};

} // namespace duckdb
