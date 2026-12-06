#include "minidb/table.hpp"
#include <stdexcept>
#include <utility>

namespace minidb {
using namespace std;
Table::Table(vector<Column> columns) : columns_(std::move(columns)) {
    if (columns_.empty() || columns_[0].type != Type::Int)
        throw runtime_error("First column must be INT (the primary key)");
    for (size_t i = 0; i < columns_.size(); ++i) {
        if (!identifier(columns_[i].name)) throw runtime_error("Invalid column name");
        for (size_t j = 0; j < i; ++j)
            if (columns_[i].name == columns_[j].name) throw runtime_error("Duplicate column name");
    }
}
const vector<Column>& Table::columns() const { return columns_; }
const vector<Row>& Table::rows() const { return rows_; }
size_t Table::columnIndex(const string& name) const {
    for (size_t i = 0; i < columns_.size(); ++i)
        if (columns_[i].name == name) return i;
    throw runtime_error("Unknown column: " + name);
}
void Table::insert(Row row) {
    if (row.size() != columns_.size()) throw runtime_error("Wrong number of values");
    for (size_t i = 0; i < row.size(); ++i)
        if (!typeMatches(row[i], columns_[i].type)) throw runtime_error("Wrong type for " + columns_[i].name);
    Integer key = get<Integer>(row[0]);
    if (index_.count(key)) throw runtime_error("Duplicate primary key");
    rows_.push_back(std::move(row));
    try { index_.emplace(key, rows_.size() - 1); }
    catch (...) { rows_.pop_back(); throw; }
}
const Row* Table::indexedLookup(Integer key) const {
    auto it = index_.find(key);
    return it == index_.end() ? nullptr : &rows_[it->second];
}
const Row* Table::linearLookup(Integer key) const {
    for (const Row& row : rows_) if (get<Integer>(row[0]) == key) return &row;
    return nullptr;
}
vector<size_t> Table::matches(const optional<Filter>& filter, AccessStats* stats) const {
    vector<size_t> positions;
    if (stats) *stats = {};
    if (filter && filter->column == 0) {
        if (stats) ++stats->indexProbes;
        auto it = index_.find(get<Integer>(filter->value));
        if (it != index_.end()) {
            positions.push_back(it->second);
            if (stats) ++stats->rowVisits;
        }
    } else {
        for (size_t i = 0; i < rows_.size(); ++i) {
            if (stats) ++stats->rowVisits;
            if (!filter || rows_[i][filter->column] == filter->value) positions.push_back(i);
        }
    }
    return positions;
}
size_t Table::update(size_t column, const Value& value, const Filter& filter, AccessStats* stats) {
    if (column == 0) throw runtime_error("Updating the primary key is not supported");
    if (!typeMatches(value, columns_.at(column).type)) throw runtime_error("Wrong value type");
    auto positions = Table::matches(filter, stats);
    for (size_t i : positions) rows_[i][column] = value;
    return positions.size();
}
size_t Table::erase(const Filter& filter, AccessStats* stats) {
    auto positions = Table::matches(filter, stats);
    // Delete in reverse position order. Swap with the last row to avoid shifting all rows.
    for (auto it = positions.rbegin(); it != positions.rend(); ++it) {
        size_t i = *it;
        Integer removed = get<Integer>(rows_[i][0]);
        if (i != rows_.size() - 1) {
            rows_[i] = std::move(rows_.back());
            index_.at(get<Integer>(rows_[i][0])) = i;
        }
        rows_.pop_back();
        index_.erase(removed);
    }
    return positions.size();
}

} // namespace minidb
