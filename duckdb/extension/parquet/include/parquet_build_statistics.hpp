//===----------------------------------------------------------------------===//
//                         DuckDB
//
// parquet_build_statistics.hpp
//
//
//===----------------------------------------------------------------------===//

#pragma once

#include "duckdb/function/table_function.hpp"

namespace duckdb {

//! build_parquet_statistics / clear_parquet_statistics: the in-memory statistics of Parquet files (lakehouse setup)
class BuildParquetStatisticsFunction {
public:
	static TableFunction GetFunction();
	static TableFunction GetListFunction();
	static TableFunction GetClearFunction();
};

} // namespace duckdb
