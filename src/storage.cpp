#include "minidb/database.hpp"
#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <utility>

namespace minidb {
using namespace std;
namespace fs = std::filesystem;
void Database::save(const fs::path& path) const {
    fs::path temporary = path;
    temporary += ".tmp";
    ofstream out(temporary, ios::trunc | ios::binary);
    if (!out) throw runtime_error("Cannot open temporary database file");
    out << "MINIDB1\n" << tables_.size() << '\n';
    for (const auto& [name, table] : tables_) {
        out << quoted(name) << ' ' << table.columns().size() << ' ' << table.rows().size() << '\n';
        for (const Column& c : table.columns())
            out << quoted(c.name) << ' ' << (c.type == Type::Int ? 'I' : 'T') << '\n';
        for (const Row& row : table.rows()) {
            for (const Value& v : row) {
                if (holds_alternative<Integer>(v)) out << get<Integer>(v) << ' ';
                else out << quoted(get<string>(v)) << ' ';
            }
            out << '\n';
        }
    }
    out.close();
    if (!out) throw runtime_error("Failed to write database file");
    // Same-directory rename replaces the snapshot on supported filesystems.
    // No fsync or transaction log: this is not power-loss-safe durability.
    error_code ec;
    fs::rename(temporary, path, ec);
    if (ec) throw runtime_error("Cannot replace database file: " + ec.message());
}
void Database::load(const fs::path& path) {
    if (!fs::exists(path)) return;
    ifstream in(path, ios::binary);
    string magic;
    size_t tableCount;
    if (!(in >> magic >> tableCount) || magic != "MINIDB1") throw runtime_error("Invalid database header");
    Database loaded;
    for (size_t t = 0; t < tableCount; ++t) {
        string name;
        size_t colCount, rowCount;
        if (!(in >> quoted(name) >> colCount >> rowCount) || colCount == 0)
            throw runtime_error("Invalid table header");
        vector<Column> cols;
        for (size_t c = 0; c < colCount; ++c) {
            string col;
            char type;
            if (!(in >> quoted(col) >> type) || (type != 'I' && type != 'T'))
                throw runtime_error("Invalid column metadata");
            cols.push_back({col, type == 'I' ? Type::Int : Type::Text});
        }
        loaded.create(name, cols);
        for (size_t r = 0; r < rowCount; ++r) {
            Row row;
            for (const Column& col : cols) {
                if (col.type == Type::Int) {
                    Integer n;
                    if (!(in >> n)) throw runtime_error("Invalid stored integer");
                    row.emplace_back(n);
                } else {
                    string s;
                    if (!(in >> quoted(s))) throw runtime_error("Invalid stored text");
                    row.emplace_back(std::move(s));
                }
            }
            loaded.table(name).insert(std::move(row)); // Rebuild index as rows are loaded.
        }
    }
    in >> ws;
    if (!in.eof()) throw runtime_error("Unexpected data after database snapshot");
    tables_ = std::move(loaded.tables_);
}

} // namespace minidb
