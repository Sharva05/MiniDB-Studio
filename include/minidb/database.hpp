#pragma once
#include "minidb/table.hpp"
#include <filesystem>
#include <map>

namespace minidb {
class Database {
    std::map<std::string, Table> tables_;
public:
    void create(const std::string& name, std::vector<Column> columns);
    Table& table(const std::string& name);
    const std::map<std::string, Table>& tables() const;
    void save(const std::filesystem::path& path) const;
    void load(const std::filesystem::path& path);
};
} // namespace minidb
