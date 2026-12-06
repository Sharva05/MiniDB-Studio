#include "minidb/database.hpp"
#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <utility>

namespace minidb {
using namespace std;
namespace fs = std::filesystem;
void Database::create(const string& name, vector<Column> columns) {
    if (!identifier(name)) throw runtime_error("Invalid table name");
    if (tables_.count(name)) throw runtime_error("Table already exists: " + name);
    tables_.emplace(name, Table(std::move(columns)));
}
Table& Database::table(const string& name) {
    auto it = tables_.find(name);
    if (it == tables_.end()) throw runtime_error("Unknown table: " + name);
    return it->second;
}
const map<string, Table>& Database::tables() const { return tables_; }

} // namespace minidb
