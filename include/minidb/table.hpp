#pragma once
#include "minidb/types.hpp"
#include <optional>
#include <unordered_map>

namespace minidb {
struct AccessStats { std::size_t rowVisits = 0, indexProbes = 0; };
class Table {
    std::vector<Column> columns_;
    std::vector<Row> rows_;
    std::unordered_map<Integer, std::size_t> index_;
public:
    explicit Table(std::vector<Column> columns);
    const std::vector<Column>& columns() const;
    const std::vector<Row>& rows() const;
    std::size_t columnIndex(const std::string& name) const;
    void insert(Row row);
    const Row* indexedLookup(Integer key) const;
    const Row* linearLookup(Integer key) const;
    std::vector<std::size_t> matches(const std::optional<Filter>& filter, AccessStats* stats = nullptr) const;
    std::size_t update(std::size_t column, const Value& value, const Filter& filter, AccessStats* stats = nullptr);
    std::size_t erase(const Filter& filter, AccessStats* stats = nullptr);
};
} // namespace minidb
