#include "duckdb/storage/statistics/additional/stats_set.hpp"

#include <algorithm>
#include <cctype>

namespace duckdb {

STATISTIC_TYPE StatisticsSet::default_type = STATISTIC_TYPE::NONE;
std::unordered_map<std::tuple<std::string, unsigned int, unsigned int>, STATISTIC_TYPE, StatisticsSetKeyHash>
    StatisticsSet::mapping;
std::unordered_map<std::string, std::unordered_map<unsigned int, std::vector<MultiColumnStatisticSpec>>>
    StatisticsSet::multi_column_mapping;
std::unordered_map<std::string, std::vector<std::vector<unsigned int>>> StatisticsSet::multi_column_sets;

void StatisticsSet::SetMultiColumnMapping(
    std::unordered_map<std::string, std::unordered_map<unsigned int, std::vector<MultiColumnStatisticSpec>>>
        new_mapping) {
	multi_column_mapping = std::move(new_mapping);
	multi_column_sets.clear();
	for (auto &table : multi_column_mapping) {
		auto &sets = multi_column_sets[table.first];
		for (auto &rowgroup : table.second) {
			for (auto &spec : rowgroup.second) {
				if (std::find(sets.begin(), sets.end(), spec.columns) == sets.end()) {
					sets.push_back(spec.columns);
				}
			}
		}
	}
}

const std::vector<MultiColumnStatisticSpec> *StatisticsSet::GetMultiColumnSpecs(const std::string &table_name,
                                                                               unsigned int rowgroup) {
	auto table = multi_column_mapping.find(table_name);
	if (table == multi_column_mapping.end()) {
		return nullptr;
	}
	auto specs = table->second.find(rowgroup);
	if (specs == table->second.end() || specs->second.empty()) {
		return nullptr;
	}
	return &specs->second;
}

const std::vector<std::vector<unsigned int>> *StatisticsSet::GetMultiColumnSets(const std::string &table_name) {
	auto sets = multi_column_sets.find(table_name);
	if (sets == multi_column_sets.end() || sets->second.empty()) {
		return nullptr;
	}
	return &sets->second;
}

std::string StatisticsSet::ColumnsToString(const std::vector<unsigned int> &columns) {
	std::string result;
	for (auto column : columns) {
		if (!result.empty()) {
			result += ';';
		}
		result += std::to_string(column);
	}
	return result;
}

static const char *const STATISTIC_TYPE_NAMES[] = {
    "NONE",           "MIN_MAX",          "CLUSTER_SMALL",     "CLUSTER_MEDIUM",      "CLUSTER_LARGE",
    "BLOOM_SMALL",    "BLOOM_MEDIUM",     "BLOOM_LARGE",       "DICTIONARY",          "BLOOM_TINY",
    "NULLSPACE_TINY", "NULLSPACE_SMALL",  "NULLSPACE_MEDIUM",  "NULLSPACE_LARGE",     "OCCUPANCY_TINY",
    "OCCUPANCY_SMALL", "OCCUPANCY_MEDIUM", "OCCUPANCY_LARGE",  "HASHED_NGRAM_TINY",   "HASHED_NGRAM_SMALL",
    "HASHED_NGRAM_MEDIUM", "HASHED_NGRAM_LARGE", "BLOOM_W50",          "BLOOM_W66",          "BLOOM_W200",
    "BLOOM_W25",           "BLOOM_W33",          "BLOOM_W4",           "BLOOM_W8",
    "BLOOM_W16"};
static_assert(sizeof(STATISTIC_TYPE_NAMES) / sizeof(STATISTIC_TYPE_NAMES[0]) == MAX_STAT + 1,
              "STATISTIC_TYPE_NAMES must have one entry per STATISTIC_TYPE in [0, MAX_STAT]");

const char *StatisticsSet::TypeToString(STATISTIC_TYPE type) {
	auto index = static_cast<int>(type);
	if (index < 0 || index > MAX_STAT) {
		return "ERROR";
	}
	return STATISTIC_TYPE_NAMES[index];
}

bool StatisticsSet::TryParseType(const std::string &input, STATISTIC_TYPE &result) {
	std::string upper;
	for (auto c : input) {
		upper += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
	}
	for (int i = 0; i <= MAX_STAT; i++) {
		if (upper == STATISTIC_TYPE_NAMES[i] || upper == std::to_string(i)) {
			result = static_cast<STATISTIC_TYPE>(i);
			return true;
		}
	}
	return false;
}

} // namespace duckdb
