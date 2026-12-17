#include "duckdb/storage/statistics/additional/file_statistics.hpp"

#include "duckdb/common/types/data_chunk.hpp"
#include "duckdb/planner/table_filter.hpp"
#include "duckdb/storage/table/column_data.hpp"
#include "duckdb/util/util.hpp"

namespace duckdb {

mutex FileStatistics::lock;
std::unordered_map<std::string, std::unordered_map<idx_t, unique_ptr<FileRowGroupStatistics>>> FileStatistics::files;

FileRowGroupStatistics *FileStatistics::Get(const std::string &file, idx_t rowgroup) {
	lock_guard<mutex> guard(lock);
	auto file_entry = files.find(file);
	if (file_entry == files.end()) {
		return nullptr;
	}
	auto entry = file_entry->second.find(rowgroup);
	return entry == file_entry->second.end() ? nullptr : entry->second.get();
}

void FileStatistics::Set(const std::string &file, idx_t rowgroup, unique_ptr<FileRowGroupStatistics> statistics) {
	lock_guard<mutex> guard(lock);
	// the additional statistics of a replaced entry are not freed (like those of DuckDB row groups): a scan that
	// started before may still use them
	files[file][rowgroup] = std::move(statistics);
}

void FileStatistics::Clear() {
	lock_guard<mutex> guard(lock);
	files.clear();
}

FilterPropagateResult FileStatistics::CheckColumn(const TableFilter &filter, BaseStatistics &stats) {
	auto result = filter.CheckStatistics(stats);
	if (result == FilterPropagateResult::FILTER_ALWAYS_FALSE || result == FilterPropagateResult::FILTER_FALSE_OR_NULL) {
		return result;
	}
	if (ColumnData::RangeFilterPrunes(filter, stats)) {
		return FilterPropagateResult::FILTER_ALWAYS_FALSE;
	}
	return result;
}

FilterPropagateResult
FileStatistics::CheckMultiColumn(const std::string &file, idx_t rowgroup, const FileRowGroupStatistics &statistics,
                                 const std::unordered_map<idx_t, MultiColumnConstraint> &constraints) {
	// as RowGroup::CheckMultiColumnStats
	bool pruned = false;
	for (auto &statistic : statistics.multi_column) {
		uint64_t eval_start_nano = Util::log_statistics || Util::track_stat_eval_time ? Util::GetTimeNano() : 0;
		auto prune_result = MultiColumnStatsState::Check(statistic, constraints);
		if (Util::log_statistics || Util::track_stat_eval_time) {
			uint64_t eval_time_nano = Util::GetTimeNano() - eval_start_nano;
			if (Util::track_stat_eval_time) {
				Util::stat_eval_time += eval_time_nano;
			}
			// only a statistic whose first column the query constrains can prune
			if (Util::log_statistics && constraints.count(statistic.columns[0])) {
				auto columns = StatisticsSet::ColumnsToString(statistic.columns);
				fprintf(stderr,
				        "%lx,%lu,%lu,EVAL_MULTI_COLUMN_STATISTICS,\"{\"\"table_id\"\":\"\"%s\"\",\"\"rowgroup\"\":%lu,"
				        "\"\"columns\"\":\"\"%s\"\",\"\"start_time\"\":%lu,\"\"result\"\":%u,\"\"eval_time\"\":%lu}\"\n",
				        Util::session_id, Util::command_count, Util::GetTime(), file.c_str(), rowgroup, columns.c_str(),
				        Util::GetTime(), (unsigned int)prune_result, eval_time_nano);
			}
		}
		if (prune_result == FilterPropagateResult::FILTER_ALWAYS_FALSE ||
		    prune_result == FilterPropagateResult::FILTER_FALSE_OR_NULL) {
			if (!Util::log_statistics) {
				return prune_result;
			}
			pruned = true;
		}
	}
	return pruned ? FilterPropagateResult::FILTER_ALWAYS_FALSE : FilterPropagateResult::NO_PRUNING_POSSIBLE;
}

//===--------------------------------------------------------------------===//
// Builder
//===--------------------------------------------------------------------===//
struct FileRowGroupStatisticsBuilder::ColumnValues {
	virtual ~ColumnValues() = default;
	bool has_null = false;
	bool has_valid = false;
	virtual void Append(Vector &vector, idx_t count) = 0;
	//! Builds the additional statistics (and frees the collected values); returns them with their size and name
	virtual void *Construct(const std::string &file, idx_t rowgroup, idx_t column, STATISTIC_TYPE default_type,
	                        idx_t &size, const char *&name) = 0;
};

namespace {

template <class T, class STORAGE = T>
struct TypedColumnValues : public FileRowGroupStatisticsBuilder::ColumnValues {
	std::vector<T> values;

	static T Convert(const STORAGE &value) {
		return value;
	}

	void Append(Vector &vector, idx_t count) override {
		UnifiedVectorFormat format;
		vector.ToUnifiedFormat(count, format);
		auto data = UnifiedVectorFormat::GetData<STORAGE>(format);
		for (idx_t i = 0; i < count; i++) {
			auto index = format.sel->get_index(i);
			if (!format.validity.RowIsValid(index)) {
				has_null = true;
				continue;
			}
			has_valid = true;
			values.push_back(Convert(data[index]));
		}
	}

	void *Construct(const std::string &file, idx_t rowgroup, idx_t column, STATISTIC_TYPE default_type, idx_t &size,
	                const char *&name) override {
		auto stats = StatisticsSet::construct<T>(values, file, NumericCast<unsigned int>(rowgroup),
		                                         NumericCast<unsigned int>(column), default_type);
		std::vector<T>().swap(values);
		size = stats ? StatisticsSet::Size<T>(stats) : 0;
		name = stats ? StatisticsSet::Name<T>(stats) : "none";
		return stats;
	}
};

template <>
std::string TypedColumnValues<std::string, string_t>::Convert(const string_t &value) {
	return value.GetString();
}

unique_ptr<FileRowGroupStatisticsBuilder::ColumnValues> CreateColumnValues(const LogicalType &type) {
	switch (type.InternalType()) {
	case PhysicalType::BOOL:
		return make_uniq<TypedColumnValues<bool>>();
	case PhysicalType::INT8:
		return make_uniq<TypedColumnValues<int8_t>>();
	case PhysicalType::INT16:
		return make_uniq<TypedColumnValues<int16_t>>();
	case PhysicalType::INT32:
		return make_uniq<TypedColumnValues<int32_t>>();
	case PhysicalType::INT64:
		return make_uniq<TypedColumnValues<int64_t>>();
	case PhysicalType::INT128:
		return make_uniq<TypedColumnValues<hugeint_t>>();
	case PhysicalType::UINT8:
		return make_uniq<TypedColumnValues<uint8_t>>();
	case PhysicalType::UINT16:
		return make_uniq<TypedColumnValues<uint16_t>>();
	case PhysicalType::UINT32:
		return make_uniq<TypedColumnValues<uint32_t>>();
	case PhysicalType::UINT64:
		return make_uniq<TypedColumnValues<uint64_t>>();
	case PhysicalType::UINT128:
		return make_uniq<TypedColumnValues<uhugeint_t>>();
	case PhysicalType::FLOAT:
		return make_uniq<TypedColumnValues<float>>();
	case PhysicalType::DOUBLE:
		return make_uniq<TypedColumnValues<double>>();
	case PhysicalType::VARCHAR:
		return make_uniq<TypedColumnValues<std::string, string_t>>();
	default:
		// nested and other types get no statistics, like in DuckDB tables
		return nullptr;
	}
}

} // namespace

FileRowGroupStatisticsBuilder::FileRowGroupStatisticsBuilder(std::string file_p, idx_t rowgroup_p,
                                                             vector<LogicalType> types_p,
                                                             STATISTIC_TYPE default_type_p)
    : file(std::move(file_p)), rowgroup(rowgroup_p), types(std::move(types_p)), default_type(default_type_p) {
	for (auto &type : types) {
		columns.push_back(CreateColumnValues(type));
	}
	if (StatisticsSet::GetMultiColumnSpecs(file, NumericCast<unsigned int>(rowgroup))) {
		multi_column_sets = StatisticsSet::GetMultiColumnSets(file);
		multi_column = make_uniq<MultiColumnStatsState>();
	}
}

FileRowGroupStatisticsBuilder::~FileRowGroupStatisticsBuilder() {
}

void FileRowGroupStatisticsBuilder::Append(DataChunk &chunk) {
	D_ASSERT(chunk.ColumnCount() == columns.size());
	for (idx_t i = 0; i < columns.size(); i++) {
		if (columns[i]) {
			columns[i]->Append(chunk.data[i], chunk.size());
		}
	}
	if (multi_column && multi_column_sets) {
		multi_column->AppendKeys(*multi_column_sets, chunk, chunk.size());
	}
	row_count += chunk.size();
}

idx_t FileRowGroupStatisticsBuilder::Finish() {
	auto result = make_uniq<FileRowGroupStatistics>();
	result->row_count = row_count;
	idx_t total_size = 0;
	for (idx_t column = 0; column < columns.size(); column++) {
		if (!columns[column]) {
			continue;
		}
		auto &values = *columns[column];
		uint64_t start_time = Util::GetTime();
		idx_t size;
		const char *name;
		auto additional_stats = values.Construct(file, rowgroup, column, default_type, size, name);
		auto stats = make_uniq<BaseStatistics>(BaseStatistics::CreateUnknown(types[column]));
		if (!values.has_null) {
			stats->Set(StatsInfo::CANNOT_HAVE_NULL_VALUES);
		}
		if (!values.has_valid) {
			stats->Set(StatsInfo::CANNOT_HAVE_VALID_VALUES);
		}
		stats->additional_stats = additional_stats;
		if (Util::log_statistics) {
			fprintf(stderr,
			        "%lx,%lu,%lu,END_INITIALISE_ADDITIONAL_STATS,\"{\"\"table_id\"\":\"\"%s\"\",\"\"rowgroup\"\":%lu,"
			        "\"\"column\"\":%lu,\"\"type\"\":\"\"%s\"\",\"\"size\"\":%lu,\"\"start_time\"\":%lu}\"\n",
			        Util::session_id, Util::command_count, Util::GetTime(), file.c_str(), rowgroup, column, name, size,
			        start_time);
		}
		if (Util::track_statistic_sizes) {
			Util::statistic_sizes.push_back({rowgroup, column, size});
		}
		total_size += size;
		result->columns[column] = std::move(stats);
	}

	auto specs = StatisticsSet::GetMultiColumnSpecs(file, NumericCast<unsigned int>(rowgroup));
	if (specs && multi_column) {
		for (auto &spec : *specs) {
			auto keys = multi_column->pending_keys.find(spec.columns);
			if (keys == multi_column->pending_keys.end()) {
				continue; // a column does not exist or has a type that cannot be part of a key
			}
			uint64_t start_time = Util::GetTime();
			auto stats = StatisticsSet::construct<std::string>(keys->second.keys, spec.type);
			if (!stats) {
				continue;
			}
			result->multi_column.push_back(MultiColumnStatistic {spec.columns, stats, keys->second.has_null});
			auto size = StatisticsSet::Size<std::string>(stats);
			auto columns_string = StatisticsSet::ColumnsToString(spec.columns);
			if (Util::log_statistics) {
				fprintf(stderr,
				        "%lx,%lu,%lu,END_INITIALISE_MULTI_COLUMN_STATS,\"{\"\"table_id\"\":\"\"%s\"\",\"\"rowgroup\"\":%lu,"
				        "\"\"columns\"\":\"\"%s\"\",\"\"type\"\":\"\"%s\"\",\"\"size\"\":%lu,\"\"start_time\"\":%lu}\"\n",
				        Util::session_id, Util::command_count, Util::GetTime(), file.c_str(), rowgroup,
				        columns_string.c_str(), StatisticsSet::Name<std::string>(stats), size, start_time);
			}
			if (Util::track_statistic_sizes) {
				Util::statistic_sizes.push_back({rowgroup, spec.columns[0], size, columns_string});
			}
			total_size += size;
		}
		multi_column.reset();
	}
	FileStatistics::Set(file, rowgroup, std::move(result));
	return total_size;
}

void FileRowGroupStatisticsBuilder::LogSchema(const std::string &file, const vector<string> &names) {
	if (!Util::log_statistics) {
		return;
	}
	std::string list;
	for (auto &name : names) {
		if (!list.empty()) {
			list += ",";
		}
		list += "\"\"" + name + "\"\"";
	}
	fprintf(stderr, "%lx,%lu,%lu,FILE_SCHEMA,\"{\"\"table_id\"\":\"\"%s\"\",\"\"columns\"\":[%s]}\"\n",
	        Util::session_id, Util::command_count, Util::GetTime(), file.c_str(), list.c_str());
}

} // namespace duckdb
