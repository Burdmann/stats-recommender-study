//===----------------------------------------------------------------------===//
//                         DuckDB
//
// duckdb/storage/statistics/additional/cluster_additional_stats.hpp
//
//
//===----------------------------------------------------------------------===//

#pragma once

#include <functional>
#include <iostream>
#include <cmath>
#include "duckdb/storage/statistics/additional/additional_stats.hpp"
#include "duckdb/common/enums/filter_propagate_result.hpp"
#include "duckdb/common/operator/comparison_operators.hpp"
#include "duckdb/storage/statistics/base_statistics.hpp"
#include "duckdb/common/enums/expression_type.hpp"
#include "duckdb/common/bit_utils.hpp"

namespace duckdb {


template <class T>
struct ClusterValueTraits {
	static bool IsNaN(T) {
		return false;
	}
	static bool IsInfinity(T) {
		return false;
	}
	static bool IsNegativeInfinity(T) {
		return false;
	}
};

template <>
struct ClusterValueTraits<float> {
	static bool IsNaN(float value) {
		return std::isnan(value);
	}
	static bool IsInfinity(float value) {
		return std::isinf(value);
	}
	static bool IsNegativeInfinity(float value) {
		return std::isinf(value) && value < 0;
	}
};

template <>
struct ClusterValueTraits<double> {
	static bool IsNaN(double value) {
		return std::isnan(value);
	}
	static bool IsInfinity(double value) {
		return std::isinf(value);
	}
	static bool IsNegativeInfinity(double value) {
		return std::isinf(value) && value < 0;
	}
};

template <class T, class Enable = void>
struct ClusterGapType {
	using type = typename std::make_unsigned<T>::type;
};

template <class T>
struct ClusterGapType<T, typename std::enable_if<std::is_floating_point<T>::value>::type> {
	using type = T;
};

template <>
struct ClusterGapType<bool, void> {
	using type = uint8_t;
};
template <>
struct ClusterGapType<duckdb::uhugeint_t, void> {
	using type = duckdb::uhugeint_t;
};
template <>
struct ClusterGapType<duckdb::hugeint_t, void> {
	using type = duckdb::uhugeint_t;
};

template <class T, unsigned int N>
class ClusterAdditionalStats : public AdditionalStats<T> {
private:
	struct DuckDBLess {
		bool operator()(const T &left, const T &right) const {
			return GreaterThan::Operation(right, left);
		}
	};
	T min_values[N];
	T max_values[N];
	static bool ConstantExactRange(T min, T max, T constant) {
		return Equals::Operation(constant, min) && Equals::Operation(constant, max);
	}
	static bool ConstantValueInRange(T min, T max, T constant) {
		return !(LessThan::Operation(constant, min) || GreaterThan::Operation(constant, max));
	}

public:
	static inline const char *GetStaticName() {
		return "cluster";
	}
	inline ClusterAdditionalStats(std::vector<T> &data) {
		Initialise(data, this);
	}

	inline static void Initialise(std::vector<T> &data, AdditionalStats<T> *stats) {
		ClusterAdditionalStats<T, N> *nstats = static_cast<ClusterAdditionalStats<T, N> *>(stats);
		unsigned int cluster_count = 0;

		int size = data.size();
		if (size == 0) {
			nstats->min_values[0] = T(1);
			nstats->max_values[0] = T(0);
			return;
		}

		std::sort(data.begin(), data.end(), DuckDBLess());
		bool has_negative_infinity = false;
		bool has_positive_infinity = false;
		bool has_nan = false;
		T negative_infinity = T();
		T positive_infinity = T();
		T nan_value = T();
		for (idx_t i = 0; i < data.size(); i++) {
			T value = data[i];
			if (ClusterValueTraits<T>::IsNaN(value)) {
				has_nan = true;
				nan_value = value;
			} else if (ClusterValueTraits<T>::IsInfinity(value)) {
				if (ClusterValueTraits<T>::IsNegativeInfinity(value)) {
					has_negative_infinity = true;
					negative_infinity = value;
				} else {
					has_positive_infinity = true;
					positive_infinity = value;
				}
			}
		}
		const bool has_special_values = has_negative_infinity || has_positive_infinity || has_nan;
		std::vector<T> finite_data;
		if (has_special_values) {
			for (idx_t i = 0; i < data.size(); i++) {
				T value = data[i];
				if (!ClusterValueTraits<T>::IsNaN(value) && !ClusterValueTraits<T>::IsInfinity(value)) {
					finite_data.push_back(value);
				}
			}
		}
		auto &cluster_data = has_special_values ? finite_data : data;

		if (N == 1 || (N < 4 && has_special_values)) {
			nstats->min_values[cluster_count] = data.front();
			nstats->max_values[cluster_count] = data.back();
			cluster_count++;
			for (int i = cluster_count; i < N; i++) {
				nstats->min_values[i] = nstats->min_values[i - 1];
				nstats->max_values[i] = nstats->max_values[i - 1];
			}
			return;
		}

		if (has_negative_infinity) {
			nstats->min_values[cluster_count] = negative_infinity;
			nstats->max_values[cluster_count++] = negative_infinity;
		}

		if (cluster_data.empty()) {
			if (has_positive_infinity) {
				nstats->min_values[cluster_count] = positive_infinity;
				nstats->max_values[cluster_count++] = positive_infinity;
			}
			if (has_nan) {
				nstats->min_values[cluster_count] = nan_value;
				nstats->max_values[cluster_count++] = nan_value;
			}
			for (int i = cluster_count; i < N; i++) {
				nstats->min_values[i] = nstats->min_values[i - 1];
				nstats->max_values[i] = nstats->max_values[i - 1];
			}
			return;
		}

		using U = typename ClusterGapType<T>::type;

		// compute gap sizes
		std::vector<std::pair<U, idx_t>> gaps; // first element of each pair stores the gap, second is the index
		for (idx_t i = 0; i + 1 < cluster_data.size(); i++) {
			const auto left = static_cast<U>(cluster_data[i]);
			const auto right = static_cast<U>(cluster_data[i + 1]);
			gaps.emplace_back(right - left, i);
		}

		// select the k largest gaps
		std::vector<idx_t> idxs;
		std::sort(gaps.begin(), gaps.end(), std::greater<std::pair<U, idx_t>>());
		unsigned long stop = N - 1;
		if (has_nan)
			stop--;
		if (has_negative_infinity)
			stop--;
		if (has_positive_infinity)
			stop--;
		for (int i = 0; i < std::min((unsigned long)gaps.size(), stop); i++) {
			if (gaps[i].first == U(0))
				break;
			idxs.push_back(gaps[i].second);
		}

		// save min/max ranges defined by those gaps in nstats
		std::sort(idxs.begin(), idxs.end());
		T start = cluster_data[0];
		for (int idx : idxs) {
			nstats->min_values[cluster_count] = start;
			nstats->max_values[cluster_count] = cluster_data[idx];
			start = cluster_data[idx + 1];
			cluster_count++;
		}

		nstats->min_values[cluster_count] = start;
		nstats->max_values[cluster_count++] = cluster_data.back();
		if (has_positive_infinity) {
			nstats->min_values[cluster_count] = positive_infinity;
			nstats->max_values[cluster_count++] = positive_infinity;
		}
		if (has_nan) {
			nstats->min_values[cluster_count] = nan_value;
			nstats->max_values[cluster_count++] = nan_value;
		}
		for (int i = cluster_count; i < N; i++) {
			nstats->min_values[i] = nstats->min_values[i - 1];
			nstats->max_values[i] = nstats->max_values[i - 1];
		}
	}

	inline static int FindLastIndexBeforePoint_Binary(T *min_values, unsigned int len, const T &constant) {
		int lo = 0;
		int hi = len - 1;
		int mid;
		if (GreaterThan::Operation(min_values[0], constant))
			return -1;

		while (lo < hi) {
			mid = (lo + hi + 1) / 2;
			if (GreaterThan::Operation(min_values[mid], constant)) {
				hi = mid - 1;
			} else if (LessThan::Operation(min_values[mid], constant)) {
				lo = mid;
			} else {
				// min_values[mid] == constant
				return mid;
			}
		}
		return lo;
	}

	inline static int FindLastIndexBeforePoint_Linear(T *min_values, unsigned int len, const T &constant) {
		for (int i = 0; i < len; i++) {
			if (GreaterThan::Operation(min_values[i], constant)) {
				return i - 1;
			}
		}
		return len - 1;
	}

	inline static int FindLastIndexBeforePoint(T *min_values, unsigned int len, const T &constant) {
		return FindLastIndexBeforePoint_Binary(min_values, len, constant);
	}

	inline static FilterPropagateResult Query_Equal(ClusterAdditionalStats<T, N> *nstats, const T &constant) {
		int idx = FindLastIndexBeforePoint(nstats->min_values, N, constant);
		if (idx == -1) {
			return FilterPropagateResult::FILTER_ALWAYS_FALSE;
		} else if (GreaterThanEquals::Operation(nstats->max_values[idx], constant)) {
			return FilterPropagateResult::NO_PRUNING_POSSIBLE;
		} else {
			return FilterPropagateResult::FILTER_ALWAYS_FALSE;
		}
	}

	inline static FilterPropagateResult Query(AdditionalStats<T> *stats, ExpressionType &comparison_type,
	                                          const T &constant) {
		ClusterAdditionalStats<T, N> *nstats = (ClusterAdditionalStats<T, N> *)stats;
		if (N == 0 || nstats->min_values[0] > nstats->max_values[0])
			return FilterPropagateResult::NO_PRUNING_POSSIBLE;

		switch (comparison_type) {
		case ExpressionType::COMPARE_EQUAL:
		case ExpressionType::COMPARE_NOT_DISTINCT_FROM:
			return Query_Equal(nstats, constant);
		case ExpressionType::COMPARE_NOTEQUAL:
		case ExpressionType::COMPARE_DISTINCT_FROM:
			return (Equals::Operation(nstats->min_values[0], nstats->max_values[N - 1]) &&
			        Equals::Operation(nstats->min_values[0], constant))
			           ? FilterPropagateResult::FILTER_ALWAYS_FALSE
					   : FilterPropagateResult::NO_PRUNING_POSSIBLE;
		case ExpressionType::COMPARE_GREATERTHANOREQUALTO:
		case ExpressionType::COMPARE_GREATERTHAN:
			return (GreaterThanEquals::Operation(nstats->max_values[N - 1], constant))
			           ? FilterPropagateResult::NO_PRUNING_POSSIBLE
					   : FilterPropagateResult::FILTER_ALWAYS_FALSE;
		case ExpressionType::COMPARE_LESSTHANOREQUALTO:
		case ExpressionType::COMPARE_LESSTHAN:
			return (LessThanEquals::Operation(nstats->min_values[0], constant))
			           ? FilterPropagateResult::NO_PRUNING_POSSIBLE
					   : FilterPropagateResult::FILTER_ALWAYS_FALSE;
			return FilterPropagateResult::NO_PRUNING_POSSIBLE;
		default:
			throw InternalException("Expression type in zonemap check not implemented");
		}
	}
	inline static FilterPropagateResult QueryRange(AdditionalStats<T> *stats, const T &start, const T &end) {
		ClusterAdditionalStats<T, N> *nstats = (ClusterAdditionalStats<T, N> *)stats;
		if (N == 0 || nstats->min_values[0] > nstats->max_values[0])
			return FilterPropagateResult::NO_PRUNING_POSSIBLE;
		int idx = FindLastIndexBeforePoint(nstats->min_values, N, start);
		if (idx == -1) {
			if (GreaterThan::Operation(nstats->min_values[0], end)) {
				return FilterPropagateResult::FILTER_ALWAYS_FALSE;
			} else {
				return FilterPropagateResult::NO_PRUNING_POSSIBLE;
			}
		} else if (GreaterThanEquals::Operation(nstats->max_values[idx], start) ||
		           (idx < N - 1 && LessThanEquals::Operation(nstats->min_values[idx + 1], end))) {
			return FilterPropagateResult::NO_PRUNING_POSSIBLE;
		} else {
			return FilterPropagateResult::FILTER_ALWAYS_FALSE;
		}
	}
	inline static size_t Size(AdditionalStats<T> *stats) {
		ClusterAdditionalStats<T, N> *nstats = (ClusterAdditionalStats<T, N> *)stats;
		return sizeof(*nstats);
	}
	inline static void Serialise(AdditionalStats<T> *stats, Serializer &serializer) {
	}
	inline static void Deserialise(AdditionalStats<T> *stats, Deserializer &deserializer) {
	}
};

//! Bytes of bound data per string cluster. Together with the lengths below a cluster takes 32 bytes, as before.
#define CLUSTER_STRING_BOUND_BYTES 22

//! The bounds of one string cluster. The prefix that min and max share is stored once, followed by the next bytes of
//! min and then of max. Each bound therefore keeps at least CLUSTER_STRING_BOUND_BYTES / 2 bytes, and more when min and
//! max share a prefix. Bounds longer than what is stored are truncated; comparisons against them are conservative.
//! Aligned to 8 bytes like the previous layout, so the size of the statistic is unchanged (8 + 32 * N bytes).
struct alignas(8) StringClusterBounds {
	duckdb::data_t data[CLUSTER_STRING_BOUND_BYTES];
	//! Bytes at the start of data shared by min and max
	uint8_t shared;
	//! Bytes of min stored after the shared prefix (the bytes of max follow them)
	uint8_t min_stored;
	//! Full lengths of min and max
	uint32_t min_size;
	uint32_t max_size;
};
static_assert(sizeof(StringClusterBounds) == 32, "a string cluster should take 32 bytes");

template <unsigned int N>
class ClusterAdditionalStats<std::string, N> : public AdditionalStats<std::string> {
private:
	StringClusterBounds bounds[N];
	struct StringComparisonResult {
		int order;
		bool exact;
	};

	static idx_t MaxStored(const StringClusterBounds &bound) {
		return MinValue<idx_t>(bound.max_size - bound.shared, CLUSTER_STRING_BOUND_BYTES - bound.shared - bound.min_stored);
	}

	static void SetBounds(StringClusterBounds &bound, const std::string &min, const std::string &max) {
		idx_t shared = 0;
		idx_t shared_limit = MinValue<idx_t>(MinValue(min.size(), max.size()), CLUSTER_STRING_BOUND_BYTES);
		while (shared < shared_limit && min[shared] == max[shared]) {
			shared++;
		}
		// split the remaining bytes between min and max; a bound that needs less leaves the rest to the other
		idx_t remaining = CLUSTER_STRING_BOUND_BYTES - shared;
		idx_t min_needed = min.size() - shared;
		idx_t max_needed = max.size() - shared;
		idx_t min_stored = MinValue(min_needed, MaxValue(remaining / 2, remaining - MinValue(max_needed, remaining)));
		idx_t max_stored = MinValue(max_needed, remaining - min_stored);

		memset(bound.data, 0, CLUSTER_STRING_BOUND_BYTES);
		memcpy(bound.data, min.data(), shared);
		memcpy(bound.data + shared, min.data() + shared, min_stored);
		memcpy(bound.data + shared + min_stored, max.data() + shared, max_stored);
		bound.shared = static_cast<uint8_t>(shared);
		bound.min_stored = static_cast<uint8_t>(min_stored);
		// strings are limited to 4 GB (string_t has a 32-bit length)
		bound.min_size = static_cast<uint32_t>(min.size());
		bound.max_size = static_cast<uint32_t>(max.size());
	}

	//! Compares value with the min (or max) of a cluster. exact is false if the bound is truncated and the order could
	//! not be determined; the order is then 0.
	static StringComparisonResult Compare(const std::string &value, const StringClusterBounds &bound, bool is_max) {
		idx_t own_offset = is_max ? bound.shared + bound.min_stored : bound.shared;
		idx_t own_stored = is_max ? MaxStored(bound) : bound.min_stored;
		idx_t stored = bound.shared + own_stored;
		idx_t size = is_max ? bound.max_size : bound.min_size;

		// compare with the stored prefix: first the shared bytes, then this bound's own bytes
		int comparison = 0;
		idx_t shared_compare = MinValue<idx_t>(value.size(), bound.shared);
		if (shared_compare > 0) {
			comparison = memcmp(value.data(), bound.data, shared_compare);
		}
		if (comparison == 0 && value.size() > bound.shared) {
			idx_t own_compare = MinValue<idx_t>(value.size() - bound.shared, own_stored);
			if (own_compare > 0) {
				comparison = memcmp(value.data() + bound.shared, bound.data + own_offset, own_compare);
			}
		}
		if (comparison != 0) {
			return StringComparisonResult {comparison < 0 ? -1 : 1, true};
		}
		// value and the stored prefix agree on their common length
		if (stored == size) {
			// the bound is stored completely
			if (value.size() < size) {
				return StringComparisonResult {-1, true};
			}
			return StringComparisonResult {value.size() > size ? 1 : 0, true};
		}
		// the bound is truncated: a value that ends within the stored prefix is a proper prefix of it
		if (value.size() <= stored) {
			return StringComparisonResult {-1, true};
		}
		return StringComparisonResult {0, false};
	}

	//! The distance between two sorted strings x <= y, reading each as a base-256 fraction in [0, 1):
	//! byte i is worth 256^-(i+1). The gap is mantissa * 256^-(exponent+8), with the mantissa normalised (top byte
	//! non-zero), so a larger gap has a smaller exponent, then a larger mantissa. Shorter strings are padded with 0x00.
	struct StringGap {
		idx_t exponent;
		uint64_t mantissa;
		bool zero;
		int index;
	};

	static uint64_t LoadBigEndian(const std::string &str, idx_t offset) {
		uint64_t result = 0;
		for (idx_t i = 0; i < 8; i++) {
			result <<= 8;
			if (offset + i < str.size()) {
				result |= static_cast<unsigned char>(str[offset + i]);
			}
		}
		return result;
	}

	static StringGap ComputeGap(const std::string &x, const std::string &y, int index) {
		idx_t common = 0;
		idx_t limit = MinValue(x.size(), y.size());
		while (common < limit && x[common] == y[common]) {
			common++;
		}
		// difference of the 16 bytes after the common prefix (y >= x, so it does not underflow); 16 rather than 8
		// bytes keep the precision when a borrow cancels leading bytes (e.g. "a\xFF\xFF..." and "b\x00\x00...")
		uint64_t x_high = LoadBigEndian(x, common), x_low = LoadBigEndian(x, common + 8);
		uint64_t y_high = LoadBigEndian(y, common), y_low = LoadBigEndian(y, common + 8);
		uint64_t low = y_low - x_low;
		uint64_t high = y_high - x_high - (y_low < x_low ? 1 : 0);

		StringGap gap {0, 0, false, index};
		idx_t zero_bytes;
		if (high != 0) {
			zero_bytes = CountZeros<uint64_t>::Leading(high) / 8;
		} else if (low != 0) {
			zero_bytes = 8 + CountZeros<uint64_t>::Leading(low) / 8;
		} else {
			gap.zero = true;
			return gap;
		}
		gap.exponent = common + zero_bytes;
		if (zero_bytes == 0) {
			gap.mantissa = high;
		} else if (zero_bytes < 8) {
			gap.mantissa = (high << (8 * zero_bytes)) | (low >> (64 - 8 * zero_bytes));
		} else {
			gap.mantissa = low << (8 * (zero_bytes - 8));
		}
		return gap;
	}

	//! Orders gaps from largest to smallest (zero gaps last)
	static bool LargerGap(const StringGap &left, const StringGap &right) {
		if (left.zero != right.zero) {
			return right.zero;
		}
		if (left.exponent != right.exponent) {
			return left.exponent < right.exponent;
		}
		if (left.mantissa != right.mantissa) {
			return left.mantissa > right.mantissa;
		}
		return left.index > right.index;
	}

public:
	static inline const char *GetStaticName() {
		return "cluster";
	}
	inline ClusterAdditionalStats(std::vector<std::string> &data) {
		Initialise(data, this);
	}

	inline static void Initialise(std::vector<std::string> &data, AdditionalStats<std::string> *stats) {
		ClusterAdditionalStats<std::string, N> *nstats = (ClusterAdditionalStats<std::string, N> *)stats;
		idx_t cluster_count = 0;

		if (N == 0)
			return;
		int size = data.size();
		if (size == 0) {
			std::string empty;
			for (idx_t i = 0; i < N; i++) {
				SetBounds(nstats->bounds[i], empty, empty);
			}
			return;
		}

		// sort the data
		std::sort(data.begin(), data.end());

		// compute gap sizes
		std::vector<StringGap> gaps;
		for (int i = 0; i < size - 1; i++) {
			gaps.push_back(ComputeGap(data[i], data[i + 1], i));
		}

		// select the k largest gaps
		std::vector<int> idxs;
		std::sort(gaps.begin(), gaps.end(), LargerGap);

		for (int i = 0; i < std::min((unsigned long)gaps.size(), (unsigned long)(N - 1)); i++) {
			if (gaps[i].zero)
				break;
			idxs.push_back(gaps[i].index);
		}

		// save min/max ranges defined by those gaps in nstats
		std::sort(idxs.begin(), idxs.end());
		int start = 0;
		for (int idx : idxs) {
			SetBounds(nstats->bounds[cluster_count], data[start], data[idx]);
			start = idx + 1;
			cluster_count++;
		}
		SetBounds(nstats->bounds[cluster_count], data[start], data.back());
		cluster_count++;
		while (cluster_count < N) {
			nstats->bounds[cluster_count] = nstats->bounds[cluster_count - 1];
			cluster_count++;
		}
	}

	inline static FilterPropagateResult Query_inner(const StringClusterBounds &bound, ExpressionType &comparison_type,
	                                                const std::string &constant) {
		auto min_comp = Compare(constant, bound, false);
		auto max_comp = Compare(constant, bound, true);
		switch (comparison_type) {
		case ExpressionType::COMPARE_EQUAL:
		case ExpressionType::COMPARE_NOT_DISTINCT_FROM:
			if (min_comp.order >= 0 && max_comp.order <= 0) {
				return FilterPropagateResult::NO_PRUNING_POSSIBLE;
			} else {
				return FilterPropagateResult::FILTER_ALWAYS_FALSE;
			}
		case ExpressionType::COMPARE_NOTEQUAL:
		case ExpressionType::COMPARE_DISTINCT_FROM:
			if (min_comp.exact && max_comp.exact && min_comp.order == 0 && max_comp.order == 0) {
				return FilterPropagateResult::FILTER_ALWAYS_FALSE;
			}
			return FilterPropagateResult::NO_PRUNING_POSSIBLE;
		case ExpressionType::COMPARE_GREATERTHANOREQUALTO:
		case ExpressionType::COMPARE_GREATERTHAN:
			return max_comp.order > 0 ? FilterPropagateResult::FILTER_ALWAYS_FALSE
			                          : FilterPropagateResult::NO_PRUNING_POSSIBLE;
		case ExpressionType::COMPARE_LESSTHAN:
		case ExpressionType::COMPARE_LESSTHANOREQUALTO:
			return min_comp.order < 0 ? FilterPropagateResult::FILTER_ALWAYS_FALSE
			                          : FilterPropagateResult::NO_PRUNING_POSSIBLE;
		default:
			throw InternalException("Expression type not implemented for string statistics zone map");
		}
	}
	inline static FilterPropagateResult Query(AdditionalStats<std::string> *stats, ExpressionType &comparison_type,
	                                          const std::string &constant) {
		ClusterAdditionalStats<std::string, N> *nstats = (ClusterAdditionalStats<std::string, N> *)stats;
		if (N == 0)
			return FilterPropagateResult::NO_PRUNING_POSSIBLE;

		for (idx_t i = 0; i < N; i++) {
			FilterPropagateResult result = Query_inner(nstats->bounds[i], comparison_type, constant);
			if (result == FilterPropagateResult::FILTER_ALWAYS_TRUE) {
				return FilterPropagateResult::NO_PRUNING_POSSIBLE;
			} else if (result == FilterPropagateResult::NO_PRUNING_POSSIBLE)
				return FilterPropagateResult::NO_PRUNING_POSSIBLE;
		}
		return FilterPropagateResult::FILTER_ALWAYS_FALSE;
	}

	inline static FilterPropagateResult QueryRange(AdditionalStats<std::string> *stats, const std::string &start,
	                                               const std::string &end) {
		ClusterAdditionalStats<std::string, N> *nstats = (ClusterAdditionalStats<std::string, N> *)stats;
		if (N == 0)
			return FilterPropagateResult::NO_PRUNING_POSSIBLE;
		// [start, end] (inclusive) misses a cluster if it ends before the cluster's min or starts after its max.
		// The comparisons are conservative for truncated bounds, as in Query_inner.
		for (idx_t i = 0; i < N; i++) {
			bool before = Compare(end, nstats->bounds[i], false).order < 0;
			bool after = Compare(start, nstats->bounds[i], true).order > 0;
			if (!before && !after) {
				return FilterPropagateResult::NO_PRUNING_POSSIBLE;
			}
		}
		return FilterPropagateResult::FILTER_ALWAYS_FALSE;
	}

	inline static size_t Size(AdditionalStats<std::string> *stats) {
		ClusterAdditionalStats<std::string, N> *nstats = (ClusterAdditionalStats<std::string, N> *)stats;
		return sizeof(*nstats);
	}
	inline static void Serialise(AdditionalStats<std::string> *stats, Serializer &serializer) {
	}
	inline static void Deserialise(AdditionalStats<std::string> *stats, Deserializer &deserializer) {
	}
};

} // namespace duckdb
