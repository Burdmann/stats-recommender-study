#include "parquet_build_statistics.hpp"

#include "parquet_reader.hpp"

#include "duckdb/common/multi_file/multi_file_reader.hpp"
#include "duckdb/main/config.hpp"
#include "duckdb/storage/statistics/additional/file_statistics.hpp"

namespace duckdb {

//! build_parquet_statistics(files): reads every row of the given Parquet files once and builds the additional
//! statistics of each of their row groups in the memory of this process (FileStatistics), where later scans of the
//! files find them. This simulates a lakehouse compute node that keeps pruning statistics for the files in object
//! storage in memory. A file is a table: its path is the table name in the -statistic-file mapping, the logs and
//! the statistics registry, and its row groups are the partitions. Returns one row per file.
struct BuildParquetStatisticsBindData : public TableFunctionData {
	shared_ptr<MultiFileList> file_list;
	unique_ptr<MultiFileReader> multi_file_reader;
};

struct BuildParquetStatisticsState : public GlobalTableFunctionState {
	MultiFileListScanData file_list_scan;
};

static unique_ptr<FunctionData> BuildParquetStatisticsBind(ClientContext &context, TableFunctionBindInput &input,
                                                           vector<LogicalType> &return_types, vector<string> &names) {
	auto result = make_uniq<BuildParquetStatisticsBindData>();
	result->multi_file_reader = MultiFileReader::Create(input.table_function);
	result->file_list = result->multi_file_reader->CreateFileList(context, input.inputs[0]);
	names = {"file", "row_groups", "rows", "statistics_bytes"};
	return_types = {LogicalType::VARCHAR, LogicalType::UBIGINT, LogicalType::UBIGINT, LogicalType::UBIGINT};
	return std::move(result);
}

static unique_ptr<GlobalTableFunctionState> BuildParquetStatisticsInit(ClientContext &context,
                                                                       TableFunctionInitInput &input) {
	auto &bind_data = input.bind_data->Cast<BuildParquetStatisticsBindData>();
	auto result = make_uniq<BuildParquetStatisticsState>();
	bind_data.file_list->InitializeScan(result->file_list_scan);
	return std::move(result);
}

static STATISTIC_TYPE DefaultStatisticType(ClientContext &context) {
	auto &options = DBConfig::GetConfig(context).options;
	if (options.custom_statistic_type_set) {
		return static_cast<STATISTIC_TYPE>(options.custom_statistic_type);
	}
	return StatisticsSet::default_type;
}

static void BuildParquetStatisticsScan(ClientContext &context, TableFunctionInput &data_p, DataChunk &output) {
	auto &bind_data = data_p.bind_data->Cast<BuildParquetStatisticsBindData>();
	auto &state = data_p.global_state->Cast<BuildParquetStatisticsState>();
	auto default_type = DefaultStatisticType(context);

	idx_t output_count = 0;
	OpenFileInfo file;
	// one file per output row; a few files per call keep each call short
	while (output_count < STANDARD_VECTOR_SIZE && bind_data.file_list->Scan(state.file_list_scan, file)) {
		ParquetOptions parquet_options(context);
		ParquetReader reader(context, file, parquet_options);
		auto &path = reader.GetFileName();

		// read every top-level column, in file order (the statistics' column index is the file column index)
		vector<LogicalType> types;
		vector<string> names;
		for (idx_t i = 0; i < reader.columns.size(); i++) {
			reader.column_ids.push_back(MultiFileLocalColumnId(i));
			reader.column_indexes.emplace_back(i);
			types.push_back(reader.columns[i].type);
			names.push_back(reader.columns[i].name);
		}
		FileRowGroupStatisticsBuilder::LogSchema(path, names);

		auto row_group_count = reader.NumRowGroups();
		idx_t total_rows = 0;
		idx_t total_size = 0;
		DataChunk chunk;
		chunk.Initialize(context, types);
		// one scan over all row groups; a chunk never spans row groups, and the scan state tells which one it is from
		vector<idx_t> row_groups;
		for (idx_t row_group = 0; row_group < row_group_count; row_group++) {
			row_groups.push_back(row_group);
		}
		ParquetReaderScanState scan_state;
		reader.InitializeScan(context, scan_state, std::move(row_groups));
		unique_ptr<FileRowGroupStatisticsBuilder> builder;
		idx_t builder_row_group = 0;
		while (true) {
			chunk.Reset();
			reader.Scan(context, scan_state, chunk);
			if (chunk.size() == 0) {
				break;
			}
			auto row_group = scan_state.group_idx_list[NumericCast<idx_t>(scan_state.current_group)];
			if (!builder || builder_row_group != row_group) {
				if (builder) {
					total_size += builder->Finish();
				}
				builder = make_uniq<FileRowGroupStatisticsBuilder>(path, row_group, types, default_type);
				builder_row_group = row_group;
			}
			builder->Append(chunk);
			total_rows += chunk.size();
		}
		if (builder) {
			total_size += builder->Finish();
		}

		output.SetValue(0, output_count, Value(path));
		output.SetValue(1, output_count, Value::UBIGINT(row_group_count));
		output.SetValue(2, output_count, Value::UBIGINT(total_rows));
		output.SetValue(3, output_count, Value::UBIGINT(total_size));
		output_count++;
	}
	output.SetCardinality(output_count);
}

TableFunction BuildParquetStatisticsFunction::GetFunction() {
	TableFunction function("build_parquet_statistics", {LogicalType::VARCHAR}, BuildParquetStatisticsScan,
	                       BuildParquetStatisticsBind, BuildParquetStatisticsInit);
	return function;
}

TableFunction BuildParquetStatisticsFunction::GetListFunction() {
	TableFunction function("build_parquet_statistics", {LogicalType::LIST(LogicalType::VARCHAR)},
	                       BuildParquetStatisticsScan, BuildParquetStatisticsBind, BuildParquetStatisticsInit);
	return function;
}

//! clear_parquet_statistics(): forgets all in-memory file statistics (e.g. before building them again)
static unique_ptr<FunctionData> ClearParquetStatisticsBind(ClientContext &context, TableFunctionBindInput &input,
                                                           vector<LogicalType> &return_types, vector<string> &names) {
	names = {"success"};
	return_types = {LogicalType::BOOLEAN};
	return make_uniq<TableFunctionData>();
}

struct ClearParquetStatisticsState : public GlobalTableFunctionState {
	bool done = false;
};

static unique_ptr<GlobalTableFunctionState> ClearParquetStatisticsInit(ClientContext &context,
                                                                       TableFunctionInitInput &input) {
	return make_uniq<ClearParquetStatisticsState>();
}

static void ClearParquetStatisticsFunction(ClientContext &context, TableFunctionInput &data_p, DataChunk &output) {
	auto &state = data_p.global_state->Cast<ClearParquetStatisticsState>();
	if (state.done) {
		return;
	}
	FileStatistics::Clear();
	output.SetValue(0, 0, Value::BOOLEAN(true));
	output.SetCardinality(1);
	state.done = true;
}

TableFunction BuildParquetStatisticsFunction::GetClearFunction() {
	return TableFunction("clear_parquet_statistics", {}, ClearParquetStatisticsFunction, ClearParquetStatisticsBind,
	                     ClearParquetStatisticsInit);
}

} // namespace duckdb
