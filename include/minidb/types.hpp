#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
#include <variant>
#include <vector>

namespace minidb {
using Integer = std::int64_t;
using Value = std::variant<Integer, std::string>;
using Row = std::vector<Value>;
enum class Type { Int, Text };
struct Column { std::string name; Type type; };
struct Filter { std::size_t column; Value value; };
std::string upper(std::string s);
std::string lower(std::string s);
bool identifier(const std::string& s);
Integer parseInteger(const std::string& s);
std::string display(const Value& v);
bool typeMatches(const Value& v, Type t);
} // namespace minidb
