#include "duckdb/storage/statistics/additional/multi_column_stats.hpp"

#include "duckdb/common/radix.hpp"
#include "duckdb/common/types/data_chunk.hpp"
#include "duckdb/common/types/vector.hpp"
#include "duckdb/planner/filter/conjunction_filter.hpp"
#include "duckdb/planner/filter/constant_filter.hpp"
#include "duckdb/planner/table_filter.hpp"

namespace duckdb {

//===--------------------------------------------------------------------===//
// MultiColumnKey
//===--------------------------------------------------------------------===//
template <class T>
static void AppendFixed(std::string &key, T value) {
	data_t buffer[sizeof(T)];
	Radix::EncodeData<T>(buffer, value);
	key.append(const_char_ptr_cast(buffer), sizeof(T));
}

static void AppendString(std::string &key, const char *data, idx_t size) {
	for (idx_t i = 0; i < size; i++) {
		key.push_back(data[i]);
		if (data[i] == '\0') {
			key.push_back('\xFF');
		}
	}
	key.push_back('\0');
	key.push_back('\0');
}

bool MultiColumnKey::SupportsType(PhysicalType type) {
	switch (type) {
	case PhysicalType::BOOL:
	case PhysicalType::INT8:
	case PhysicalType::INT16:
	case PhysicalType::INT32:
	case PhysicalType::INT64:
	case PhysicalType::INT128:
	case PhysicalType::UINT8:
	case PhysicalType::UINT16:
	case PhysicalType::UINT32:
	case PhysicalType::UINT64:
	case PhysicalType::UINT128:
	case PhysicalType::FLOAT:
	case PhysicalType::DOUBLE:
	case PhysicalType::VARCHAR:
		return true;
	default:
		return false;
	}
}

template <class T>
static void AppendFixed(std::string &key, const UnifiedVectorFormat &format, idx_t index) {
	AppendFixed<T>(key, UnifiedVectorFormat::GetData<T>(format)[index]);
}

void MultiColumnKey::Encode(const UnifiedVectorFormat &format, PhysicalType type, idx_t index, std::string &key) {
	switch (type) {
	case PhysicalType::BOOL:
		return AppendFixed<bool>(key, format, index);
	case PhysicalType::INT8:
		return AppendFixed<int8_t>(key, format, index);
	case PhysicalType::INT16:
		return AppendFixed<int16_t>(key, format, index);
	case PhysicalType::INT32:
		return AppendFixed<int32_t>(key, format, index);
	case PhysicalType::INT64:
		return AppendFixed<int64_t>(key, format, index);
	case PhysicalType::INT128:
		return AppendFixed<hugeint_t>(key, format, index);
	case PhysicalType::UINT8:
		return AppendFixed<uint8_t>(key, format, index);
	case PhysicalType::UINT16:
		return AppendFixed<uint16_t>(key, format, index);
	case PhysicalType::UINT32:
		return AppendFixed<uint32_t>(key, format, index);
	case PhysicalType::UINT64:
		return AppendFixed<uint64_t>(key, format, index);
	case PhysicalType::UINT128:
		return AppendFixed<uhugeint_t>(key, format, index);
	case PhysicalType::FLOAT:
		return AppendFixed<float>(key, format, index);
	case PhysicalType::DOUBLE:
		return AppendFixed<double>(key, format, index);
	case PhysicalType::VARCHAR: {
		auto &value = UnifiedVectorFormat::GetData<string_t>(format)[index];
		return AppendString(key, value.GetData(), value.GetSize());
	}
	default:
		throw InternalException("Unsupported type for a multi-column statistics key");
	}
}

void MultiColumnKey::Encode(const Value &value, std::string &key) {
	D_ASSERT(!value.IsNull());
	switch (value.type().InternalType()) {
	case PhysicalType::BOOL:
		return AppendFixed<bool>(key, value.GetValueUnsafe<bool>());
	case PhysicalType::INT8:
		return AppendFixed<int8_t>(key, value.GetValueUnsafe<int8_t>());
	case PhysicalType::INT16:
		return AppendFixed<int16_t>(key, value.GetValueUnsafe<int16_t>());
	case PhysicalType::INT32:
		return AppendFixed<int32_t>(key, value.GetValueUnsafe<int32_t>());
	case PhysicalType::INT64:
		return AppendFixed<int64_t>(key, value.GetValueUnsafe<int64_t>());
	case PhysicalType::INT128:
		return AppendFixed<hugeint_t>(key, value.GetValueUnsafe<hugeint_t>());
	case PhysicalType::UINT8:
		return AppendFixed<uint8_t>(key, value.GetValueUnsafe<uint8_t>());
	case PhysicalType::UINT16:
		return AppendFixed<uint16_t>(key, value.GetValueUnsafe<uint16_t>());
	case PhysicalType::UINT32:
		return AppendFixed<uint32_t>(key, value.GetValueUnsafe<uint32_t>());
	case PhysicalType::UINT64:
		return AppendFixed<uint64_t>(key, value.GetValueUnsafe<uint64_t>());
	case PhysicalType::UINT128:
		return AppendFixed<uhugeint_t>(key, value.GetValueUnsafe<uhugeint_t>());
	case PhysicalType::FLOAT:
		return AppendFixed<float>(key, value.GetValueUnsafe<float>());
	case PhysicalType::DOUBLE:
		return AppendFixed<double>(key, value.GetValueUnsafe<double>());
	case PhysicalType::VARCHAR: {
		auto &str = StringValue::Get(value);
		return AppendString(key, str.data(), str.size());
	}
	default:
		throw InternalException("Unsupported type for a multi-column statistics key");
	}
}

bool MultiColumnKey::PrefixSuccessor(const std::string &prefix, std::string &result) {
	result = prefix;
	while (!result.empty() && static_cast<unsigned char>(result.back()) == 0xFF) {
		result.pop_back();
	}
	if (result.empty()) {
		return false;
	}
	result.back() = static_cast<char>(static_cast<unsigned char>(result.back()) + 1);
	return true;
}

//===--------------------------------------------------------------------===//
// MultiColumnConstraint
//===--------------------------------------------------------------------===//
void MultiColumnConstraint::Collect(const TableFilter &filter, const LogicalType &column_type) {
	switch (filter.filter_type) {
	case TableFilterType::CONJUNCTION_AND:
		for (auto &child : filter.Cast<ConjunctionAndFilter>().child_filters) {
			Collect(*child, column_type);
		}
		return;
	case TableFilterType::CONSTANT_COMPARISON:
		break;
	default:
		return;
	}
	auto &comparison = filter.Cast<ConstantFilter>();
	auto &constant = comparison.constant;
	if (!constant.IsNull()) {
		// comparing NULL with a constant never passes (NOT DISTINCT FROM a non-NULL constant included)
		rejects_null = true;
	}
	if (constant.IsNull() || constant.type() != column_type || !MultiColumnKey::SupportsType(column_type.InternalType())) {
		return;
	}
	// strict bounds are used as inclusive ones: a larger range is still a correct (if less tight) one
	switch (comparison.comparison_type) {
	case ExpressionType::COMPARE_EQUAL:
	case ExpressionType::COMPARE_NOT_DISTINCT_FROM:
		has_equal = true;
		equal = constant;
		break;
	case ExpressionType::COMPARE_GREATERTHAN:
	case ExpressionType::COMPARE_GREATERTHANOREQUALTO:
		if (!has_lower || constant > lower) {
			has_lower = true;
			lower = constant;
		}
		break;
	case ExpressionType::COMPARE_LESSTHAN:
	case ExpressionType::COMPARE_LESSTHANOREQUALTO:
		if (!has_upper || constant < upper) {
			has_upper = true;
			upper = constant;
		}
		break;
	default:
		break;
	}
}

//===--------------------------------------------------------------------===//
// MultiColumnStatsState
//===--------------------------------------------------------------------===//
void MultiColumnStatsState::AppendKeys(const std::vector<std::vector<unsigned int>> &column_sets, DataChunk &chunk,
                                       idx_t count) {
	std::unordered_map<unsigned int, UnifiedVectorFormat> formats;
	std::string key;
	for (auto &columns : column_sets) {
		bool supported = true;
		for (auto column : columns) {
			if (column >= chunk.ColumnCount() || !MultiColumnKey::SupportsType(chunk.data[column].GetType().InternalType())) {
				supported = false;
				break;
			}
			if (formats.find(column) == formats.end()) {
				chunk.data[column].ToUnifiedFormat(count, formats[column]);
			}
		}
		if (!supported) {
			continue;
		}
		auto &pending = pending_keys[columns];
		pending.has_null.resize(columns.size(), false);
		for (idx_t row = 0; row < count; row++) {
			key.clear();
			bool row_has_null = false;
			for (idx_t i = 0; i < columns.size(); i++) {
				auto &format = formats[columns[i]];
				auto index = format.sel->get_index(row);
				if (!format.validity.RowIsValid(index)) {
					// keep going: every column that is NULL in a left-out row has to be remembered
					row_has_null = true;
					pending.has_null[i] = true;
					continue;
				}
				if (!row_has_null) {
					MultiColumnKey::Encode(format, chunk.data[columns[i]].GetType().InternalType(), index, key);
				}
			}
			if (!row_has_null) {
				pending.keys.push_back(key);
			}
		}
	}
}

FilterPropagateResult
MultiColumnStatsState::Check(const MultiColumnStatistic &statistic,
                             const std::unordered_map<idx_t, MultiColumnConstraint> &constraints) {
	auto &columns = statistic.columns;
	// rows left out of the keys (NULL in some column) must be rejected by the filters
	for (idx_t i = 0; i < columns.size(); i++) {
		if (!statistic.has_null[i]) {
			continue;
		}
		auto entry = constraints.find(columns[i]);
		if (entry == constraints.end() || !entry->second.rejects_null) {
			return FilterPropagateResult::NO_PRUNING_POSSIBLE;
		}
	}
	// equalities on a prefix of the columns
	std::string prefix;
	idx_t equal_count = 0;
	const MultiColumnConstraint *next = nullptr;
	for (; equal_count < columns.size(); equal_count++) {
		auto entry = constraints.find(columns[equal_count]);
		if (entry == constraints.end()) {
			break;
		}
		if (!entry->second.has_equal) {
			next = &entry->second;
			break;
		}
		MultiColumnKey::Encode(entry->second.equal, prefix);
	}
	if (equal_count == columns.size()) {
		auto comparison = ExpressionType::COMPARE_EQUAL;
		return StatisticsSet::Query(statistic.stats, comparison, prefix);
	}

	// followed by an optional range on the next column: [prefix + lower, successor(prefix + upper)]
	bool has_lower = next && next->has_lower;
	bool has_upper = next && next->has_upper;
	std::string start = prefix;
	if (has_lower) {
		MultiColumnKey::Encode(next->lower, start);
	}
	std::string end_prefix = prefix;
	if (has_upper) {
		MultiColumnKey::Encode(next->upper, end_prefix);
	}
	std::string end;
	bool has_start = !start.empty();
	bool has_end;
	if (has_upper && equal_count + 1 == columns.size()) {
		// the range is on the last column: no key extends prefix + upper, so it is an exact (inclusive) end
		end = end_prefix;
		has_end = true;
	} else {
		// keys continue after prefix (+ upper): end at the smallest string above all of them. Any real key starting
		// with that successor is longer than it, so the inclusive end does not admit an extra key.
		has_end = !end_prefix.empty() && MultiColumnKey::PrefixSuccessor(end_prefix, end);
	}

	if (has_start && has_end) {
		return StatisticsSet::QueryRange(statistic.stats, start, end);
	}
	if (has_start) {
		auto comparison = ExpressionType::COMPARE_GREATERTHANOREQUALTO;
		return StatisticsSet::Query(statistic.stats, comparison, start);
	}
	if (has_end) {
		auto comparison = ExpressionType::COMPARE_LESSTHANOREQUALTO;
		return StatisticsSet::Query(statistic.stats, comparison, end);
	}
	return FilterPropagateResult::NO_PRUNING_POSSIBLE;
}

} // namespace duckdb
