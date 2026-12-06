#include "minidb/types.hpp"
#include <charconv>
#include <cctype>
#include <stdexcept>

namespace minidb {
using namespace std;
string upper(string s) {
    for (char& c : s) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    return s;
}
string lower(string s) {
    for (char& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return s;
}
bool identifier(const string& s) {
    if (s.empty() || !(isalpha(static_cast<unsigned char>(s[0])) || s[0] == '_')) return false;
    for (char c : s) if (!(isalnum(static_cast<unsigned char>(c)) || c == '_')) return false;
    return true;
}
Integer parseInteger(const string& s) {
    Integer result = 0;
    auto parsed = from_chars(s.data(), s.data() + s.size(), result);
    if (parsed.ec != errc{} || parsed.ptr != s.data() + s.size())
        throw runtime_error("Invalid integer: " + s);
    return result;
}
string display(const Value& v) {
    return holds_alternative<Integer>(v) ? to_string(get<Integer>(v)) : get<string>(v);
}
bool typeMatches(const Value& v, Type t) {
    return t == Type::Int ? holds_alternative<Integer>(v) : holds_alternative<string>(v);
}

} // namespace minidb
