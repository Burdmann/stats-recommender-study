#include "duckdb/main/profiling_info.hpp"

#include "duckdb/common/enum_util.hpp"
#include "duckdb/main/query_profiler.hpp"
#include "duckdb/logging/log_manager.hpp"

#include "yyjson.hpp"

using namespace duckdb_yyjson; // NOLINT

namespace duckdb {

ProfilingInfo::ProfilingInfo(const profiler_settings_t &n_settings, const idx_t depth) : settings(n_settings) {
	// Expand.
	if (depth == 0) {
		settings.insert(MetricsType::QUERY_NAME);
	} else {
		settings.insert(MetricsType::OPERATOR_NAME);
		settings.insert(MetricsType::OPERATOR_TYPE);
	}
	for (const auto &metric : settings) {
		Expand(expanded_settings, metric);
	}

	// Reduce.
	if (depth == 0) {
		auto op_metrics = DefaultOperatorSettings();
		for (const auto metric : op_metrics) {
			settings.erase(metric);
		}
	} else {
		auto root_metrics = DefaultRootSettings();
		for (const auto metric : root_metrics) {
			settings.erase(metric);
		}
	}
	ResetMetrics();
}

profiler_settings_t ProfilingInfo::DefaultSettings() {
	return {MetricsType::QUERY_NAME,
	        MetricsType::BLOCKED_THREAD_TIME,
	        MetricsType::SYSTEM_PEAK_BUFFER_MEMORY,
	        MetricsType::SYSTEM_PEAK_TEMP_DIR_SIZE,
	        MetricsType::CPU_TIME,
	        MetricsType::EXTRA_INFO,
	        MetricsType::CUMULATIVE_CARDINALITY,
	        MetricsType::OPERATOR_NAME,
	        MetricsType::OPERATOR_TYPE,
	        MetricsType::OPERATOR_CARDINALITY,
	        MetricsType::CUMULATIVE_ROWS_SCANNED,
	        MetricsType::OPERATOR_ROWS_SCANNED,
	        MetricsType::ACTUAL_ROWS_SCANNED,
	        MetricsType::CUMULATIVE_ACTUAL_ROWS_SCANNED,
	        MetricsType::FILTER_INPUT_ROWS,
	        MetricsType::CUMULATIVE_FILTER_INPUT_ROWS,
	        MetricsType::ROWS_IN_QUALIFYING_PARTITIONS,
	        MetricsType::CUMULATIVE_ROWS_IN_QUALIFYING_PARTITIONS,
	        MetricsType::OPERATOR_TIMING,
	        MetricsType::CUSTOM_STATISTICS_TIME,
	        MetricsType::CUMULATIVE_CUSTOM_STATISTICS_TIME,
	        MetricsType::ROW_SCAN_TIME,
	        MetricsType::CUMULATIVE_ROW_SCAN_TIME,
	        MetricsType::RESULT_SET_SIZE,
	        MetricsType::LATENCY,
	        MetricsType::ROWS_RETURNED,
	        MetricsType::TOTAL_BYTES_READ,
	        MetricsType::TOTAL_BYTES_WRITTEN};
}

profiler_settings_t ProfilingInfo::DefaultRootSettings() {
	return {MetricsType::QUERY_NAME, MetricsType::BLOCKED_THREAD_TIME, MetricsType::LATENCY,
	        MetricsType::CUMULATIVE_CUSTOM_STATISTICS_TIME,
	        MetricsType::CUMULATIVE_ROW_SCAN_TIME,
	        MetricsType::CUMULATIVE_ACTUAL_ROWS_SCANNED,
	        MetricsType::CUMULATIVE_FILTER_INPUT_ROWS,
	        MetricsType::CUMULATIVE_ROWS_IN_QUALIFYING_PARTITIONS,
	        MetricsType::ROWS_RETURNED};
}

profiler_settings_t ProfilingInfo::DefaultOperatorSettings() {
	return {MetricsType::OPERATOR_CARDINALITY, MetricsType::OPERATOR_ROWS_SCANNED, MetricsType::OPERATOR_TIMING,
	        MetricsType::CUSTOM_STATISTICS_TIME, MetricsType::ROW_SCAN_TIME, MetricsType::ACTUAL_ROWS_SCANNED,
	        MetricsType::FILTER_INPUT_ROWS, MetricsType::ROWS_IN_QUALIFYING_PARTITIONS,
	        MetricsType::OPERATOR_NAME, MetricsType::OPERATOR_TYPE, MetricsType::STATISTICS_SIZE};
}

void ProfilingInfo::ResetMetrics() {
	metrics.clear();
	for (auto &metric : expanded_settings) {
		if (MetricsUtils::IsOptimizerMetric(metric) || MetricsUtils::IsPhaseTimingMetric(metric)) {
			metrics[metric] = Value::CreateValue(0.0);
			continue;
		}

		switch (metric) {
		case MetricsType::QUERY_NAME:
			metrics[metric] = Value::CreateValue("");
			break;
		case MetricsType::LATENCY:
		case MetricsType::BLOCKED_THREAD_TIME:
		case MetricsType::CPU_TIME:
		case MetricsType::OPERATOR_TIMING:
		case MetricsType::CUSTOM_STATISTICS_TIME:
		case MetricsType::CUMULATIVE_CUSTOM_STATISTICS_TIME:
		case MetricsType::ROW_SCAN_TIME:
		case MetricsType::CUMULATIVE_ROW_SCAN_TIME:
			metrics[metric] = Value::CreateValue(0.0);
			break;
		case MetricsType::STATISTICS_SIZE:
			break;
		case MetricsType::OPERATOR_NAME:
			metrics[metric] = Value::CreateValue("");
			break;
		case MetricsType::OPERATOR_TYPE:
			metrics[metric] = Value::CreateValue<uint8_t>(0);
			break;
		case MetricsType::ROWS_RETURNED:
		case MetricsType::RESULT_SET_SIZE:
		case MetricsType::CUMULATIVE_CARDINALITY:
		case MetricsType::OPERATOR_CARDINALITY:
		case MetricsType::CUMULATIVE_ROWS_SCANNED:
		case MetricsType::OPERATOR_ROWS_SCANNED:
		case MetricsType::ACTUAL_ROWS_SCANNED:
		case MetricsType::CUMULATIVE_ACTUAL_ROWS_SCANNED:
		case MetricsType::FILTER_INPUT_ROWS:
		case MetricsType::CUMULATIVE_FILTER_INPUT_ROWS:
		case MetricsType::ROWS_IN_QUALIFYING_PARTITIONS:
		case MetricsType::CUMULATIVE_ROWS_IN_QUALIFYING_PARTITIONS:
		case MetricsType::SYSTEM_PEAK_BUFFER_MEMORY:
		case MetricsType::SYSTEM_PEAK_TEMP_DIR_SIZE:
		case MetricsType::TOTAL_BYTES_READ:
		case MetricsType::TOTAL_BYTES_WRITTEN:
			metrics[metric] = Value::CreateValue<uint64_t>(0);
			break;
		case MetricsType::EXTRA_INFO:
			break;
		default:
			throw InternalException("MetricsType" + EnumUtil::ToString(metric) + "not implemented");
		}
	}
}

bool ProfilingInfo::Enabled(const profiler_settings_t &settings, const MetricsType metric) {
	if (settings.find(metric) != settings.end()) {
		return true;
	}
	return false;
}

void ProfilingInfo::Expand(profiler_settings_t &settings, const MetricsType metric) {
	settings.insert(metric);

	switch (metric) {
	case MetricsType::CPU_TIME:
		settings.insert(MetricsType::OPERATOR_TIMING);
		return;
	case MetricsType::CUMULATIVE_CARDINALITY:
		settings.insert(MetricsType::OPERATOR_CARDINALITY);
		return;
	case MetricsType::CUMULATIVE_ROWS_SCANNED:
		settings.insert(MetricsType::OPERATOR_ROWS_SCANNED);
		return;
	case MetricsType::CUMULATIVE_CUSTOM_STATISTICS_TIME:
		settings.insert(MetricsType::CUSTOM_STATISTICS_TIME);
		return;
	case MetricsType::CUMULATIVE_ROW_SCAN_TIME:
		settings.insert(MetricsType::ROW_SCAN_TIME);
		return;
	case MetricsType::CUMULATIVE_ACTUAL_ROWS_SCANNED:
		settings.insert(MetricsType::ACTUAL_ROWS_SCANNED);
		return;
	case MetricsType::CUMULATIVE_FILTER_INPUT_ROWS:
		settings.insert(MetricsType::FILTER_INPUT_ROWS);
		return;
	case MetricsType::CUMULATIVE_ROWS_IN_QUALIFYING_PARTITIONS:
		settings.insert(MetricsType::ROWS_IN_QUALIFYING_PARTITIONS);
		return;
	case MetricsType::CUMULATIVE_OPTIMIZER_TIMING:
	case MetricsType::ALL_OPTIMIZERS: {
		auto optimizer_metrics = MetricsUtils::GetOptimizerMetrics();
		for (const auto optimizer_metric : optimizer_metrics) {
			settings.insert(optimizer_metric);
		}
		return;
	}
	default:
		return;
	}
}

string ProfilingInfo::GetMetricAsString(const MetricsType metric) const {
	if (!Enabled(settings, metric)) {
		throw InternalException("Metric %s not enabled", EnumUtil::ToString(metric));
	}

	if (metric == MetricsType::EXTRA_INFO) {
		string result;
		for (auto &it : extra_info) {
			if (!result.empty()) {
				result += ", ";
			}
			result += StringUtil::Format("%s: %s", it.first, it.second);
		}
		return "\"" + result + "\"";
	}
	if (metric == MetricsType::STATISTICS_SIZE) {
		return StringUtil::Format("%llu statistic size entries", statistic_sizes.size());
	}

	// The metric cannot be NULL and must be initialized.
	D_ASSERT(!metrics.at(metric).IsNull());
	if (metric == MetricsType::OPERATOR_TYPE) {
		auto type = PhysicalOperatorType(metrics.at(metric).GetValue<uint8_t>());
		return EnumUtil::ToString(type);
	}
	return metrics.at(metric).ToString();
}

void ProfilingInfo::WriteMetricsToLog(ClientContext &context) {
	auto &logger = Logger::Get(context);
	if (logger.ShouldLog(MetricsLogType::NAME, MetricsLogType::LEVEL)) {
		for (auto &metric : settings) {
			if (metric == MetricsType::STATISTICS_SIZE) {
				if (!statistic_sizes.empty()) {
					logger.WriteLog(MetricsLogType::NAME, MetricsLogType::LEVEL,
					                MetricsLogType::ConstructLogMessage(
					                    metric, Value::CreateValue(GetMetricAsString(metric))));
				}
				continue;
			}
			logger.WriteLog(MetricsLogType::NAME, MetricsLogType::LEVEL,
			                MetricsLogType::ConstructLogMessage(metric, metrics[metric]));
		}
	}
}

void ProfilingInfo::WriteMetricsToJSON(yyjson_mut_doc *doc, yyjson_mut_val *dest) {
	for (auto &metric : settings) {
		auto metric_str = StringUtil::Lower(EnumUtil::ToString(metric));
		auto key_val = yyjson_mut_strcpy(doc, metric_str.c_str());
		auto key_ptr = yyjson_mut_get_str(key_val);

		if (metric == MetricsType::EXTRA_INFO) {
			auto extra_info_obj = yyjson_mut_obj(doc);

			for (auto &it : extra_info) {
				auto &key = it.first;
				auto &value = it.second;
				auto splits = StringUtil::Split(value, "\n");
				if (splits.size() > 1) {
					auto list_items = yyjson_mut_arr(doc);
					for (auto &split : splits) {
						yyjson_mut_arr_add_strcpy(doc, list_items, split.c_str());
					}
					yyjson_mut_obj_add_val(doc, extra_info_obj, key.c_str(), list_items);
				} else {
					yyjson_mut_obj_add_strcpy(doc, extra_info_obj, key.c_str(), value.c_str());
				}
			}
			yyjson_mut_obj_add_val(doc, dest, key_ptr, extra_info_obj);
			continue;
		}
		if (metric == MetricsType::STATISTICS_SIZE) {
			if (statistic_sizes.empty()) {
				continue;
			}
			auto entries = statistic_sizes;
			std::sort(entries.begin(), entries.end(), [](const StatisticSizeInfo &left, const StatisticSizeInfo &right) {
				return std::tie(left.partition_index, left.column_index, left.columns) <
				       std::tie(right.partition_index, right.column_index, right.columns);
			});
			entries.erase(std::unique(entries.begin(), entries.end(),
			                          [](const StatisticSizeInfo &left, const StatisticSizeInfo &right) {
				                          return left.partition_index == right.partition_index &&
				                                 left.column_index == right.column_index &&
				                                 left.columns == right.columns;
			                          }),
			              entries.end());
			auto sizes = yyjson_mut_arr(doc);
			for (auto &entry : entries) {
				auto size = yyjson_mut_obj(doc);
				yyjson_mut_obj_add_uint(doc, size, "partition_index", entry.partition_index);
				yyjson_mut_obj_add_uint(doc, size, "column_index", entry.column_index);
				yyjson_mut_obj_add_uint(doc, size, "size_bytes", entry.size_bytes);
				if (!entry.columns.empty()) {
					yyjson_mut_obj_add_strcpy(doc, size, "columns", entry.columns.c_str());
				}
				yyjson_mut_arr_add_val(sizes, size);
			}
			yyjson_mut_obj_add_val(doc, dest, key_ptr, sizes);
			continue;
		}

		// The metric cannot be NULL, and should have been 0 initialized.
		D_ASSERT(!metrics[metric].IsNull());

		if (MetricsUtils::IsOptimizerMetric(metric) || MetricsUtils::IsPhaseTimingMetric(metric)) {
			yyjson_mut_obj_add_real(doc, dest, key_ptr, metrics[metric].GetValue<double>());
			continue;
		}

		switch (metric) {
		case MetricsType::QUERY_NAME:
		case MetricsType::OPERATOR_NAME:
			yyjson_mut_obj_add_strcpy(doc, dest, key_ptr, metrics[metric].GetValue<string>().c_str());
			break;
		case MetricsType::LATENCY:
		case MetricsType::BLOCKED_THREAD_TIME:
		case MetricsType::CPU_TIME:
		case MetricsType::OPERATOR_TIMING:
		case MetricsType::CUSTOM_STATISTICS_TIME:
		case MetricsType::CUMULATIVE_CUSTOM_STATISTICS_TIME:
		case MetricsType::ROW_SCAN_TIME:
		case MetricsType::CUMULATIVE_ROW_SCAN_TIME:
			yyjson_mut_obj_add_real(doc, dest, key_ptr, metrics[metric].GetValue<double>());
			break;
		case MetricsType::OPERATOR_TYPE: {
			yyjson_mut_obj_add_strcpy(doc, dest, key_ptr, GetMetricAsString(metric).c_str());
			break;
		}
		case MetricsType::ROWS_RETURNED:
		case MetricsType::RESULT_SET_SIZE:
		case MetricsType::CUMULATIVE_CARDINALITY:
		case MetricsType::OPERATOR_CARDINALITY:
		case MetricsType::CUMULATIVE_ROWS_SCANNED:
		case MetricsType::OPERATOR_ROWS_SCANNED:
		case MetricsType::ACTUAL_ROWS_SCANNED:
		case MetricsType::CUMULATIVE_ACTUAL_ROWS_SCANNED:
		case MetricsType::FILTER_INPUT_ROWS:
		case MetricsType::CUMULATIVE_FILTER_INPUT_ROWS:
		case MetricsType::ROWS_IN_QUALIFYING_PARTITIONS:
		case MetricsType::CUMULATIVE_ROWS_IN_QUALIFYING_PARTITIONS:
		case MetricsType::SYSTEM_PEAK_BUFFER_MEMORY:
		case MetricsType::SYSTEM_PEAK_TEMP_DIR_SIZE:
		case MetricsType::TOTAL_BYTES_READ:
		case MetricsType::TOTAL_BYTES_WRITTEN: {
			yyjson_mut_obj_add_uint(doc, dest, key_ptr, metrics[metric].GetValue<uint64_t>());
			break;
		}
		default:
			throw NotImplementedException("MetricsType %s not implemented", EnumUtil::ToString(metric));
		}
	}
}

} // namespace duckdb
