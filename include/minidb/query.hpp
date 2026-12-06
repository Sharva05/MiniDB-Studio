#pragma once
#include "minidb/database.hpp"
#include <iosfwd>

namespace minidb {
struct Result { bool changed = false; bool exit = false; };
// Optional structured result for Studio; CLI uses its existing text output.
struct QueryDetails {
    std::string statement, table, accessMethod, reason;
    std::vector<std::string> columns;
    std::vector<Row> rows;
    std::size_t rowCount = 0, tableRows = 0, rowsScanned = 0, indexProbes = 0;
    bool explained = false, truncated = false;
};
Result execute(Database& db, const std::string& sql, std::ostream& out,
               QueryDetails* details = nullptr);
} // namespace minidb
