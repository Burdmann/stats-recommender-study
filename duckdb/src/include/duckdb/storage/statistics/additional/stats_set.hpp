//===----------------------------------------------------------------------===//
//                         DuckDB
//
// duckdb/storage/statistics/additional/stats_set.hpp
//
//
//===----------------------------------------------------------------------===//

#pragma once

#include "duckdb/storage/statistics/additional/additional_stats.hpp"
#include "duckdb/storage/statistics/additional/empty_additional_stats.hpp"
#include "duckdb/storage/statistics/additional/cluster_additional_stats.hpp"
#include "duckdb/storage/statistics/additional/bloom_additional_stats.hpp"
#include "duckdb/storage/statistics/additional/dictionary_additional_stats.hpp"
#include "duckdb/storage/statistics/additional/hashed_ngram_additional_stats.hpp"
#include "duckdb/storage/statistics/additional/nullspace_additional_stats.hpp"
#include "duckdb/storage/statistics/additional/occupancy_additional_stats.hpp"
#include <functional>
#include <string>
#include <type_traits>

namespace duckdb {

template <class T>
using NONE = EmptyAdditionalStats<T>;
template <class T>
using MIN_MAX = ClusterAdditionalStats<T, 1>;
template <class T>
using CLUSTER_SMALL = ClusterAdditionalStats<T, 10>;
template <class T>
using CLUSTER_MEDIUM = ClusterAdditionalStats<T, 50>;
template <class T>
using CLUSTER_LARGE = ClusterAdditionalStats<T, 200>;
template <class T>
using BLOOM_SMALL = BloomAdditionalStats<T, 20, 1, 1>;
template <class T>
using BLOOM_MEDIUM = BloomAdditionalStats<T, 100, 1, 1>;
template <class T>
using BLOOM_LARGE = BloomAdditionalStats<T, 400, 1, 2>;
template <class T>
using DICTIONARY = DictionaryAdditionalStats<T, 300>;
template <class T>
using BLOOM_TINY = BloomAdditionalStats<T, 2, 1, 1>;
// Blooms with N 64-bit words and one hash function, like BLOOM_MEDIUM (100 words), for comparing single- and
// multi-column blooms at an equal space budget (halves, quarters and thirds of 200, 100 and 16 words)
template <class T>
using BLOOM_W50 = BloomAdditionalStats<T, 50, 1, 1>;
template <class T>
using BLOOM_W66 = BloomAdditionalStats<T, 66, 1, 1>;
template <class T>
using BLOOM_W200 = BloomAdditionalStats<T, 200, 1, 1>;
template <class T>
using BLOOM_W25 = BloomAdditionalStats<T, 25, 1, 1>;
template <class T>
using BLOOM_W33 = BloomAdditionalStats<T, 33, 1, 1>;
// quarter, half and whole of a 16-word budget
template <class T>
using BLOOM_W4 = BloomAdditionalStats<T, 4, 1, 1>;
template <class T>
using BLOOM_W8 = BloomAdditionalStats<T, 8, 1, 1>;
template <class T>
using BLOOM_W16 = BloomAdditionalStats<T, 16, 1, 1>;
template <class T>
using NULLSPACE_TINY = NullspaceAdditionalStats<T, 2>;
template <class T>
using NULLSPACE_SMALL = NullspaceAdditionalStats<T, 20>;
template <class T>
using NULLSPACE_MEDIUM = NullspaceAdditionalStats<T, 100>;
template <class T>
using NULLSPACE_LARGE = NullspaceAdditionalStats<T, 400>;
template <class T>
using OCCUPANCY_TINY = OccupancyAdditionalStats<T, 2>;
template <class T>
using OCCUPANCY_SMALL = OccupancyAdditionalStats<T, 20>;
template <class T>
using OCCUPANCY_MEDIUM = OccupancyAdditionalStats<T, 100>;
template <class T>
using OCCUPANCY_LARGE = OccupancyAdditionalStats<T, 400>;
template <class T>
using HASHED_NGRAM_TINY = typename std::conditional<std::is_same<T, std::string>::value,
                                                    HashedNGramAdditionalStats<T, 3, 2, 1>, NONE<T>>::type;
template <class T>
using HASHED_NGRAM_SMALL = typename std::conditional<std::is_same<T, std::string>::value,
                                                     HashedNGramAdditionalStats<T, 3, 20, 1>, NONE<T>>::type;
template <class T>
using HASHED_NGRAM_MEDIUM = typename std::conditional<std::is_same<T, std::string>::value,
                                                      HashedNGramAdditionalStats<T, 3, 100, 1>, NONE<T>>::type;
template <class T>
using HASHED_NGRAM_LARGE = typename std::conditional<std::is_same<T, std::string>::value,
                                                     HashedNGramAdditionalStats<T, 3, 400, 3>, NONE<T>>::type;

#define MAX_STAT 29

enum class STATISTIC_TYPE : int8_t {
	ERROR = -1,
	NONE = 0,
	MIN_MAX = 1,
	CLUSTER_SMALL = 2,
	CLUSTER_MEDIUM = 3,
	CLUSTER_LARGE = 4,
	BLOOM_SMALL = 5,
	BLOOM_MEDIUM = 6,
	BLOOM_LARGE = 7,
	DICTIONARY = 8,
	BLOOM_TINY = 9,
	NULLSPACE_TINY = 10,
	NULLSPACE_SMALL = 11,
	NULLSPACE_MEDIUM = 12,
	NULLSPACE_LARGE = 13,
	OCCUPANCY_TINY = 14,
	OCCUPANCY_SMALL = 15,
	OCCUPANCY_MEDIUM = 16,
	OCCUPANCY_LARGE = 17,
	HASHED_NGRAM_TINY = 18,
	HASHED_NGRAM_SMALL = 19,
	HASHED_NGRAM_MEDIUM = 20,
	HASHED_NGRAM_LARGE = 21,
	BLOOM_W50 = 22,
	BLOOM_W66 = 23,
	BLOOM_W200 = 24,
	BLOOM_W25 = 25,
	BLOOM_W33 = 26,
	BLOOM_W4 = 27,
	BLOOM_W8 = 28,
	BLOOM_W16 = 29
};

struct StatisticsSetKeyHash {
	size_t operator()(const std::tuple<std::string, unsigned int, unsigned int> &key) const {
		auto hash = std::hash<std::string>()(std::get<0>(key));
		hash = hash * 31 + std::hash<int>()(std::get<1>(key));
		return hash * 31 + std::hash<int>()(std::get<2>(key));
	}
};

//! A statistic built over several columns of one row group. The columns are combined into one order-preserving key
//! (see MultiColumnKey); their order here is the lexicographic order of that key.
struct MultiColumnStatisticSpec {
	std::vector<unsigned int> columns;
	STATISTIC_TYPE type;
};

class StatisticsSet {
public:
	static STATISTIC_TYPE default_type;
	static std::unordered_map<std::tuple<std::string, unsigned int, unsigned int>, STATISTIC_TYPE, StatisticsSetKeyHash>
	    mapping;
	//! Multi-column statistics from the -statistic-file: table name -> rowgroup -> statistics
	static std::unordered_map<std::string, std::unordered_map<unsigned int, std::vector<MultiColumnStatisticSpec>>>
	    multi_column_mapping;
	//! For every table in multi_column_mapping, the distinct column lists used in any of its row groups
	static std::unordered_map<std::string, std::vector<std::vector<unsigned int>>> multi_column_sets;

	//! Replaces multi_column_mapping (and recomputes multi_column_sets)
	static void SetMultiColumnMapping(
	    std::unordered_map<std::string, std::unordered_map<unsigned int, std::vector<MultiColumnStatisticSpec>>>
	        new_mapping);
	//! The multi-column statistics to build for a row group, or nullptr if there are none
	static const std::vector<MultiColumnStatisticSpec> *GetMultiColumnSpecs(const std::string &table_name,
	                                                                        unsigned int rowgroup);
	//! The column lists for which a table needs multi-column keys collected, or nullptr if there are none
	static const std::vector<std::vector<unsigned int>> *GetMultiColumnSets(const std::string &table_name);
	//! Formats a column list as in the statistic file, e.g. "3;7"
	static std::string ColumnsToString(const std::vector<unsigned int> &columns);

	//! Name of a statistic type as used by the `custom_statistic_type` setting (e.g. "MIN_MAX")
	static const char *TypeToString(STATISTIC_TYPE type);
	//! Parses a statistic type from its name (case-insensitive, e.g. "min_max") or its number (e.g. "1")
	static bool TryParseType(const std::string &input, STATISTIC_TYPE &result);

	static inline FilterPropagateResult QueryLike(AdditionalStats<std::string> *stats, const std::string &pattern) {
		switch (stats->type) {
		case STATISTIC_TYPE::HASHED_NGRAM_TINY:
			return HASHED_NGRAM_TINY<std::string>::QueryLike(stats, pattern);
		case STATISTIC_TYPE::HASHED_NGRAM_SMALL:
			return HASHED_NGRAM_SMALL<std::string>::QueryLike(stats, pattern);
		case STATISTIC_TYPE::HASHED_NGRAM_MEDIUM:
			return HASHED_NGRAM_MEDIUM<std::string>::QueryLike(stats, pattern);
		case STATISTIC_TYPE::HASHED_NGRAM_LARGE:
			return HASHED_NGRAM_LARGE<std::string>::QueryLike(stats, pattern);
		default:
			return FilterPropagateResult::NO_PRUNING_POSSIBLE;
		}
	}

	static inline FilterPropagateResult QueryContains(AdditionalStats<std::string> *stats, const std::string &literal) {
		switch (stats->type) {
		case STATISTIC_TYPE::HASHED_NGRAM_TINY:
			return HASHED_NGRAM_TINY<std::string>::QueryContains(stats, literal);
		case STATISTIC_TYPE::HASHED_NGRAM_SMALL:
			return HASHED_NGRAM_SMALL<std::string>::QueryContains(stats, literal);
		case STATISTIC_TYPE::HASHED_NGRAM_MEDIUM:
			return HASHED_NGRAM_MEDIUM<std::string>::QueryContains(stats, literal);
		case STATISTIC_TYPE::HASHED_NGRAM_LARGE:
			return HASHED_NGRAM_LARGE<std::string>::QueryContains(stats, literal);
		default:
			return FilterPropagateResult::NO_PRUNING_POSSIBLE;
		}
	}

	template <class T>
	static inline AdditionalStats<T> *construct(std::vector<T> &data, STATISTIC_TYPE type) {
		AdditionalStats<T> *res;
		switch (type) {
		case STATISTIC_TYPE::ERROR:
			throw std::invalid_argument("Cannot initialise statistics of type -1");
		case STATISTIC_TYPE::NONE:
			res = new NONE<T>(data);
			break;
		case STATISTIC_TYPE::MIN_MAX:
			res = new MIN_MAX<T>(data);
			break;
		case STATISTIC_TYPE::CLUSTER_SMALL:
			res = new CLUSTER_SMALL<T>(data);
			break;
		case STATISTIC_TYPE::CLUSTER_MEDIUM:
			res = new CLUSTER_MEDIUM<T>(data);
			break;
		case STATISTIC_TYPE::CLUSTER_LARGE:
			res = new CLUSTER_LARGE<T>(data);
			break;
		case STATISTIC_TYPE::BLOOM_SMALL:
			res = new BLOOM_SMALL<T>(data);
			break;
		case STATISTIC_TYPE::BLOOM_MEDIUM:
			res = new BLOOM_MEDIUM<T>(data);
			break;
		case STATISTIC_TYPE::BLOOM_LARGE:
			res = new BLOOM_LARGE<T>(data);
			break;
		case STATISTIC_TYPE::DICTIONARY:
			res = new DICTIONARY<T>(data);
			break;
		case STATISTIC_TYPE::BLOOM_TINY:
			res = new BLOOM_TINY<T>(data);
			break;
		case STATISTIC_TYPE::BLOOM_W50:
			res = new BLOOM_W50<T>(data);
			break;
		case STATISTIC_TYPE::BLOOM_W66:
			res = new BLOOM_W66<T>(data);
			break;
		case STATISTIC_TYPE::BLOOM_W200:
			res = new BLOOM_W200<T>(data);
			break;
		case STATISTIC_TYPE::BLOOM_W25:
			res = new BLOOM_W25<T>(data);
			break;
		case STATISTIC_TYPE::BLOOM_W33:
			res = new BLOOM_W33<T>(data);
			break;
		case STATISTIC_TYPE::BLOOM_W4:
			res = new BLOOM_W4<T>(data);
			break;
		case STATISTIC_TYPE::BLOOM_W8:
			res = new BLOOM_W8<T>(data);
			break;
		case STATISTIC_TYPE::BLOOM_W16:
			res = new BLOOM_W16<T>(data);
			break;
		case STATISTIC_TYPE::NULLSPACE_TINY:
			res = new NULLSPACE_TINY<T>(data);
			break;
		case STATISTIC_TYPE::NULLSPACE_SMALL:
			res = new NULLSPACE_SMALL<T>(data);
			break;
		case STATISTIC_TYPE::NULLSPACE_MEDIUM:
			res = new NULLSPACE_MEDIUM<T>(data);
			break;
		case STATISTIC_TYPE::NULLSPACE_LARGE:
			res = new NULLSPACE_LARGE<T>(data);
			break;
		case STATISTIC_TYPE::OCCUPANCY_TINY:
			res = new OCCUPANCY_TINY<T>(data);
			break;
		case STATISTIC_TYPE::OCCUPANCY_SMALL:
			res = new OCCUPANCY_SMALL<T>(data);
			break;
		case STATISTIC_TYPE::OCCUPANCY_MEDIUM:
			res = new OCCUPANCY_MEDIUM<T>(data);
			break;
		case STATISTIC_TYPE::OCCUPANCY_LARGE:
			res = new OCCUPANCY_LARGE<T>(data);
			break;
		case STATISTIC_TYPE::HASHED_NGRAM_TINY:
			res = new HASHED_NGRAM_TINY<T>(data);
			break;
		case STATISTIC_TYPE::HASHED_NGRAM_SMALL:
			res = new HASHED_NGRAM_SMALL<T>(data);
			break;
		case STATISTIC_TYPE::HASHED_NGRAM_MEDIUM:
			res = new HASHED_NGRAM_MEDIUM<T>(data);
			break;
		case STATISTIC_TYPE::HASHED_NGRAM_LARGE:
			res = new HASHED_NGRAM_LARGE<T>(data);
			break;
		default:
			return NULL;
		}
		res->type = type;
		return res;
	}

	template <class T>
	static inline AdditionalStats<T> *construct(std::vector<T> &data, std::string table_name, unsigned int rowgroup,
	                                            unsigned int column, STATISTIC_TYPE fallback_type) {
		auto ptr = mapping.find(std::make_tuple(table_name, rowgroup, column));
		if (ptr == mapping.end())
			return construct(data, fallback_type);
		else
			return construct(data, ptr->second);
	}

	template <class T>
	static inline FilterPropagateResult Query(AdditionalStats<T> *stats, ExpressionType comparison_type,
	                                          const T &constant) {
		switch (stats->type) {
		case STATISTIC_TYPE::ERROR:
			throw std::invalid_argument("Cannot initialise statistics of type -1");
		case STATISTIC_TYPE::NONE:
			return NONE<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::MIN_MAX:
			return MIN_MAX<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::CLUSTER_SMALL:
			return CLUSTER_SMALL<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::CLUSTER_MEDIUM:
			return CLUSTER_MEDIUM<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::CLUSTER_LARGE:
			return CLUSTER_LARGE<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::BLOOM_SMALL:
			return BLOOM_SMALL<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::BLOOM_MEDIUM:
			return BLOOM_MEDIUM<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::BLOOM_LARGE:
			return BLOOM_LARGE<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::DICTIONARY:
			return DICTIONARY<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::BLOOM_TINY:
			return BLOOM_TINY<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::BLOOM_W50:
			return BLOOM_W50<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::BLOOM_W66:
			return BLOOM_W66<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::BLOOM_W200:
			return BLOOM_W200<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::BLOOM_W25:
			return BLOOM_W25<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::BLOOM_W33:
			return BLOOM_W33<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::BLOOM_W4:
			return BLOOM_W4<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::BLOOM_W8:
			return BLOOM_W8<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::BLOOM_W16:
			return BLOOM_W16<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::NULLSPACE_TINY:
			return NULLSPACE_TINY<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::NULLSPACE_SMALL:
			return NULLSPACE_SMALL<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::NULLSPACE_MEDIUM:
			return NULLSPACE_MEDIUM<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::NULLSPACE_LARGE:
			return NULLSPACE_LARGE<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::OCCUPANCY_TINY:
			return OCCUPANCY_TINY<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::OCCUPANCY_SMALL:
			return OCCUPANCY_SMALL<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::OCCUPANCY_MEDIUM:
			return OCCUPANCY_MEDIUM<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::OCCUPANCY_LARGE:
			return OCCUPANCY_LARGE<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::HASHED_NGRAM_TINY:
			return HASHED_NGRAM_TINY<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::HASHED_NGRAM_SMALL:
			return HASHED_NGRAM_SMALL<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::HASHED_NGRAM_MEDIUM:
			return HASHED_NGRAM_MEDIUM<T>::Query(stats, comparison_type, constant);
		case STATISTIC_TYPE::HASHED_NGRAM_LARGE:
			return HASHED_NGRAM_LARGE<T>::Query(stats, comparison_type, constant);
		default:
			return FilterPropagateResult::NO_PRUNING_POSSIBLE;
		}
	}
	template <class T>
	static inline FilterPropagateResult QueryRange(AdditionalStats<T> *stats, const T &start, const T &end) {
		switch (stats->type) {
		case STATISTIC_TYPE::ERROR:
			throw std::invalid_argument("Cannot initialise statistics of type -1");
		case STATISTIC_TYPE::NONE:
			return NONE<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::MIN_MAX:
			return MIN_MAX<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::CLUSTER_SMALL:
			return CLUSTER_SMALL<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::CLUSTER_MEDIUM:
			return CLUSTER_MEDIUM<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::CLUSTER_LARGE:
			return CLUSTER_LARGE<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::BLOOM_SMALL:
			return BLOOM_SMALL<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::BLOOM_MEDIUM:
			return BLOOM_MEDIUM<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::BLOOM_LARGE:
			return BLOOM_LARGE<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::DICTIONARY:
			return DICTIONARY<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::BLOOM_TINY:
			return BLOOM_TINY<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::BLOOM_W50:
			return BLOOM_W50<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::BLOOM_W66:
			return BLOOM_W66<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::BLOOM_W200:
			return BLOOM_W200<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::BLOOM_W25:
			return BLOOM_W25<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::BLOOM_W33:
			return BLOOM_W33<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::BLOOM_W4:
			return BLOOM_W4<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::BLOOM_W8:
			return BLOOM_W8<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::BLOOM_W16:
			return BLOOM_W16<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::NULLSPACE_TINY:
			return NULLSPACE_TINY<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::NULLSPACE_SMALL:
			return NULLSPACE_SMALL<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::NULLSPACE_MEDIUM:
			return NULLSPACE_MEDIUM<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::NULLSPACE_LARGE:
			return NULLSPACE_LARGE<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::OCCUPANCY_TINY:
			return OCCUPANCY_TINY<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::OCCUPANCY_SMALL:
			return OCCUPANCY_SMALL<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::OCCUPANCY_MEDIUM:
			return OCCUPANCY_MEDIUM<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::OCCUPANCY_LARGE:
			return OCCUPANCY_LARGE<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::HASHED_NGRAM_TINY:
			return HASHED_NGRAM_TINY<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::HASHED_NGRAM_SMALL:
			return HASHED_NGRAM_SMALL<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::HASHED_NGRAM_MEDIUM:
			return HASHED_NGRAM_MEDIUM<T>::QueryRange(stats, start, end);
		case STATISTIC_TYPE::HASHED_NGRAM_LARGE:
			return HASHED_NGRAM_LARGE<T>::QueryRange(stats, start, end);
		default:
			return FilterPropagateResult::NO_PRUNING_POSSIBLE;
		}
	}
	template <class T>
	static inline idx_t Size(AdditionalStats<T> *stats) {
		switch (stats->type) {
		case STATISTIC_TYPE::ERROR:
			throw std::invalid_argument("Cannot initialise statistics of type -1");
		case STATISTIC_TYPE::NONE:
			return NONE<T>::Size(stats);
		case STATISTIC_TYPE::MIN_MAX:
			return MIN_MAX<T>::Size(stats);
		case STATISTIC_TYPE::CLUSTER_SMALL:
			return CLUSTER_SMALL<T>::Size(stats);
		case STATISTIC_TYPE::CLUSTER_MEDIUM:
			return CLUSTER_MEDIUM<T>::Size(stats);
		case STATISTIC_TYPE::CLUSTER_LARGE:
			return CLUSTER_LARGE<T>::Size(stats);
		case STATISTIC_TYPE::BLOOM_SMALL:
			return BLOOM_SMALL<T>::Size(stats);
		case STATISTIC_TYPE::BLOOM_MEDIUM:
			return BLOOM_MEDIUM<T>::Size(stats);
		case STATISTIC_TYPE::BLOOM_LARGE:
			return BLOOM_LARGE<T>::Size(stats);
		case STATISTIC_TYPE::DICTIONARY:
			return DICTIONARY<T>::Size(stats);
		case STATISTIC_TYPE::BLOOM_TINY:
			return BLOOM_TINY<T>::Size(stats);
		case STATISTIC_TYPE::BLOOM_W50:
			return BLOOM_W50<T>::Size(stats);
		case STATISTIC_TYPE::BLOOM_W66:
			return BLOOM_W66<T>::Size(stats);
		case STATISTIC_TYPE::BLOOM_W200:
			return BLOOM_W200<T>::Size(stats);
		case STATISTIC_TYPE::BLOOM_W25:
			return BLOOM_W25<T>::Size(stats);
		case STATISTIC_TYPE::BLOOM_W33:
			return BLOOM_W33<T>::Size(stats);
		case STATISTIC_TYPE::BLOOM_W4:
			return BLOOM_W4<T>::Size(stats);
		case STATISTIC_TYPE::BLOOM_W8:
			return BLOOM_W8<T>::Size(stats);
		case STATISTIC_TYPE::BLOOM_W16:
			return BLOOM_W16<T>::Size(stats);
		case STATISTIC_TYPE::NULLSPACE_TINY:
			return NULLSPACE_TINY<T>::Size(stats);
		case STATISTIC_TYPE::NULLSPACE_SMALL:
			return NULLSPACE_SMALL<T>::Size(stats);
		case STATISTIC_TYPE::NULLSPACE_MEDIUM:
			return NULLSPACE_MEDIUM<T>::Size(stats);
		case STATISTIC_TYPE::NULLSPACE_LARGE:
			return NULLSPACE_LARGE<T>::Size(stats);
		case STATISTIC_TYPE::OCCUPANCY_TINY:
			return OCCUPANCY_TINY<T>::Size(stats);
		case STATISTIC_TYPE::OCCUPANCY_SMALL:
			return OCCUPANCY_SMALL<T>::Size(stats);
		case STATISTIC_TYPE::OCCUPANCY_MEDIUM:
			return OCCUPANCY_MEDIUM<T>::Size(stats);
		case STATISTIC_TYPE::OCCUPANCY_LARGE:
			return OCCUPANCY_LARGE<T>::Size(stats);
		case STATISTIC_TYPE::HASHED_NGRAM_TINY:
			return HASHED_NGRAM_TINY<T>::Size(stats);
		case STATISTIC_TYPE::HASHED_NGRAM_SMALL:
			return HASHED_NGRAM_SMALL<T>::Size(stats);
		case STATISTIC_TYPE::HASHED_NGRAM_MEDIUM:
			return HASHED_NGRAM_MEDIUM<T>::Size(stats);
		case STATISTIC_TYPE::HASHED_NGRAM_LARGE:
			return HASHED_NGRAM_LARGE<T>::Size(stats);
		default:
			return 0;
		}
	}
	template <class T>
	static inline const char *Name(AdditionalStats<T> *stats) {
		switch (stats->type) {
		case STATISTIC_TYPE::ERROR:
			throw std::invalid_argument("Cannot initialise statistics of type -1");
		case STATISTIC_TYPE::NONE:
			return NONE<T>::GetStaticName();
		case STATISTIC_TYPE::MIN_MAX:
			return MIN_MAX<T>::GetStaticName();
		case STATISTIC_TYPE::CLUSTER_SMALL:
			return CLUSTER_SMALL<T>::GetStaticName();
		case STATISTIC_TYPE::CLUSTER_MEDIUM:
			return CLUSTER_MEDIUM<T>::GetStaticName();
		case STATISTIC_TYPE::CLUSTER_LARGE:
			return CLUSTER_LARGE<T>::GetStaticName();
		case STATISTIC_TYPE::BLOOM_SMALL:
			return BLOOM_SMALL<T>::GetStaticName();
		case STATISTIC_TYPE::BLOOM_MEDIUM:
			return BLOOM_MEDIUM<T>::GetStaticName();
		case STATISTIC_TYPE::BLOOM_LARGE:
			return BLOOM_LARGE<T>::GetStaticName();
		case STATISTIC_TYPE::DICTIONARY:
			return DICTIONARY<T>::GetStaticName();
		case STATISTIC_TYPE::BLOOM_TINY:
			return BLOOM_TINY<T>::GetStaticName();
		case STATISTIC_TYPE::BLOOM_W50:
			return BLOOM_W50<T>::GetStaticName();
		case STATISTIC_TYPE::BLOOM_W66:
			return BLOOM_W66<T>::GetStaticName();
		case STATISTIC_TYPE::BLOOM_W200:
			return BLOOM_W200<T>::GetStaticName();
		case STATISTIC_TYPE::BLOOM_W25:
			return BLOOM_W25<T>::GetStaticName();
		case STATISTIC_TYPE::BLOOM_W33:
			return BLOOM_W33<T>::GetStaticName();
		case STATISTIC_TYPE::BLOOM_W4:
			return BLOOM_W4<T>::GetStaticName();
		case STATISTIC_TYPE::BLOOM_W8:
			return BLOOM_W8<T>::GetStaticName();
		case STATISTIC_TYPE::BLOOM_W16:
			return BLOOM_W16<T>::GetStaticName();
		case STATISTIC_TYPE::NULLSPACE_TINY:
			return NULLSPACE_TINY<T>::GetStaticName();
		case STATISTIC_TYPE::NULLSPACE_SMALL:
			return NULLSPACE_SMALL<T>::GetStaticName();
		case STATISTIC_TYPE::NULLSPACE_MEDIUM:
			return NULLSPACE_MEDIUM<T>::GetStaticName();
		case STATISTIC_TYPE::NULLSPACE_LARGE:
			return NULLSPACE_LARGE<T>::GetStaticName();
		case STATISTIC_TYPE::OCCUPANCY_TINY:
			return OCCUPANCY_TINY<T>::GetStaticName();
		case STATISTIC_TYPE::OCCUPANCY_SMALL:
			return OCCUPANCY_SMALL<T>::GetStaticName();
		case STATISTIC_TYPE::OCCUPANCY_MEDIUM:
			return OCCUPANCY_MEDIUM<T>::GetStaticName();
		case STATISTIC_TYPE::OCCUPANCY_LARGE:
			return OCCUPANCY_LARGE<T>::GetStaticName();
		case STATISTIC_TYPE::HASHED_NGRAM_TINY:
			return HASHED_NGRAM_TINY<T>::GetStaticName();
		case STATISTIC_TYPE::HASHED_NGRAM_SMALL:
			return HASHED_NGRAM_SMALL<T>::GetStaticName();
		case STATISTIC_TYPE::HASHED_NGRAM_MEDIUM:
			return HASHED_NGRAM_MEDIUM<T>::GetStaticName();
		case STATISTIC_TYPE::HASHED_NGRAM_LARGE:
			return HASHED_NGRAM_LARGE<T>::GetStaticName();
		default:
			return "error";
		}
	}
};
} // namespace duckdb
