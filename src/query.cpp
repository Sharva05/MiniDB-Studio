#include "minidb/query.hpp"
#include <cctype>
#include <ostream>
#include <stdexcept>
#include <utility>

namespace minidb {
using namespace std;
namespace {
// Tokenizer: keeps quoted text intact, recognizes punctuation and SQL-style doubled quotes.
enum class TokenKind { Word, Text, Symbol };
struct Token { TokenKind kind; string text; };
vector<Token> tokenize(const string& sql) {
    vector<Token> tokens;
    const string symbols = "(),=*;";
    size_t i = 0;
    while (i < sql.size()) {
        char c = sql[i];
        if (isspace(static_cast<unsigned char>(c))) { ++i; continue; }
        if (c == '\'') {
            string value;
            bool closed = false;
            ++i;
            while (i < sql.size()) {
                char ch = sql[i++];
                if (ch == '\'') {
                    if (i < sql.size() && sql[i] == '\'') { value += '\''; ++i; }
                    else { closed = true; break; }
                } else value += ch;
            }
            if (!closed) throw runtime_error("Unterminated text literal");
            tokens.push_back({TokenKind::Text, std::move(value)});
        } else if (symbols.find(c) != string::npos) {
            tokens.push_back({TokenKind::Symbol, string(1, c)});
            ++i;
        } else {
            size_t begin = i;
            while (i < sql.size() && !isspace(static_cast<unsigned char>(sql[i])) &&
                   symbols.find(sql[i]) == string::npos && sql[i] != '\'') ++i;
            tokens.push_back({TokenKind::Word, sql.substr(begin, i - begin)});
        }
    }
    return tokens;
}
class Parser {
    vector<Token> tokens_;
    size_t pos_ = 0;
public:
    explicit Parser(const string& sql) : tokens_(tokenize(sql)) {}
    bool empty() const { return pos_ == tokens_.size(); }
    bool take(const string& expected) {
        if (empty() || tokens_[pos_].kind == TokenKind::Text || upper(tokens_[pos_].text) != expected) return false;
        ++pos_;
        return true;
    }
    void expect(const string& expected) {
        if (!take(expected)) throw runtime_error("Expected " + expected);
    }
    string name() {
        if (empty() || tokens_[pos_].kind != TokenKind::Word || !identifier(tokens_[pos_].text))
            throw runtime_error("Expected identifier");
        return lower(tokens_[pos_++].text);
    }
    Value value(Type type) {
        if (empty()) throw runtime_error("Expected a value");
        const Token& t = tokens_[pos_++];
        if (type == Type::Text && t.kind == TokenKind::Text) return t.text;
        if (type == Type::Int && t.kind == TokenKind::Word) return parseInteger(t.text);
        throw runtime_error(type == Type::Text ? "TEXT requires single quotes" : "Expected an integer");
    }
    Filter filter(const Table& table) {
        size_t c = table.columnIndex(name());
        expect("=");
        return {c, value(table.columns()[c].type)};
    }
    void finish() {
        take(";");
        if (!empty()) throw runtime_error("Unexpected token: " + tokens_[pos_].text);
    }
};

void describeAccess(QueryDetails& d, const Table& table, const optional<Filter>& filter) {
    d.tableRows = table.rows().size();
    if (filter && filter->column == 0) {
        d.accessMethod = "HASH INDEX";
        d.reason = "Equality on integer primary key: use unordered_map lookup.";
    } else {
        d.accessMethod = "FULL SCAN";
        d.reason = filter ? "No index on the filtered column; inspect every row."
                          : "No WHERE predicate; visit every row.";
    }
}

void printHelp(ostream& out) {
    out << "CREATE TABLE students (id INT PRIMARY KEY, name TEXT, age INT);\n"
        << "INSERT INTO students VALUES (1, 'Rahul', 21);\n"
        << "SELECT * FROM students [WHERE id = 1];\n"
        << "EXPLAIN SELECT * FROM students WHERE id = 1;\n"
        << "UPDATE students SET age = 22 WHERE id = 1;\n"
        << "DELETE FROM students WHERE id = 1;\n"
        << "SHOW TABLES;  DESCRIBE students;  HELP;  EXIT;\n"
        << "One command per line. First column is always the integer primary key.\n";
}
} // namespace
Result execute(Database& db, const string& sql, ostream& out, QueryDetails* details) {
    if (details) *details = {};
    Parser p(sql);
    if (p.empty()) return {};
    bool explain = p.take("EXPLAIN");
    if (explain) p.expect("SELECT");
    if (!explain && p.take("CREATE")) {
        if (details) details->statement = "CREATE";
        p.expect("TABLE");
        string table = p.name();
        p.expect("(");
        vector<Column> cols;
        do {
            string name = p.name();
            Type type;
            if (p.take("INT")) type = Type::Int;
            else if (p.take("TEXT")) type = Type::Text;
            else throw runtime_error("Supported types: INT, TEXT");
            if (p.take("PRIMARY")) {
                p.expect("KEY");
                if (!cols.empty() || type != Type::Int) throw runtime_error("Only first INT column can be primary key");
            }
            cols.push_back({name, type});
        } while (p.take(","));
        p.expect(")"); p.finish();
        db.create(table, std::move(cols));
        out << "Table created: " << table << '\n';
        return {true, false};
    }
    if (!explain && p.take("INSERT")) {
        if (details) { details->statement = "INSERT"; details->rowCount = 1; }
        p.expect("INTO");
        Table& table = db.table(p.name());
        p.expect("VALUES"); p.expect("(");
        Row row;
        for (size_t i = 0; i < table.columns().size(); ++i) {
            if (i) p.expect(",");
            row.push_back(p.value(table.columns()[i].type));
        }
        p.expect(")"); p.finish();
        table.insert(std::move(row));
        out << "1 row inserted.\n";
        return {true, false};
    }
    if (explain || p.take("SELECT")) {
        p.expect("*"); p.expect("FROM");
        string name = p.name();
        Table& table = db.table(name);
        optional<Filter> filter;
        if (p.take("WHERE")) filter = p.filter(table);
        p.finish();
        QueryDetails plan;
        plan.statement = explain ? "EXPLAIN" : "SELECT";
        plan.table = name;
        plan.explained = explain;
        describeAccess(plan, table, filter);
        if (explain) {
            out << plan.accessMethod << " on " << name << ": " << plan.reason << '\n';
            if (details) *details = std::move(plan);
            return {};
        }
        AccessStats stats;
        auto positions = table.matches(filter, details ? &stats : nullptr);
        if (details) {
            plan.rowCount = positions.size();
            // Count visits at the row-access level, not internal hash bucket comparisons.
            plan.indexProbes = stats.indexProbes;
            plan.rowsScanned = stats.rowVisits;
            for (const auto& c : table.columns()) plan.columns.push_back(c.name);
            constexpr size_t limit = 500;
            for (size_t i : positions) {
                if (plan.rows.size() == limit) break;
                plan.rows.push_back(table.rows()[i]);
            }
            plan.truncated = positions.size() > limit;
            *details = std::move(plan);
            out << positions.size() << " row(s) returned.\n";
        } else {
            for (const auto& c : table.columns()) out << c.name << '\t';
            out << '\n';
            for (size_t i : positions) {
                for (const Value& v : table.rows()[i]) out << display(v) << '\t';
                out << '\n';
            }
            out << positions.size() << " row(s) returned.\n";
        }
        return {};
    }
    if (p.take("UPDATE")) {
        string name = p.name();
        Table& table = db.table(name);
        p.expect("SET");
        size_t col = table.columnIndex(p.name());
        p.expect("=");
        Value value = p.value(table.columns()[col].type);
        p.expect("WHERE");
        Filter filter = p.filter(table);
        p.finish();
        if (details) { details->statement = "UPDATE"; details->table = name; describeAccess(*details, table, filter); }
        AccessStats stats;
        size_t n = table.update(col, value, filter, details ? &stats : nullptr);
        if (details) { details->rowCount = n; details->indexProbes = stats.indexProbes; details->rowsScanned = stats.rowVisits; }
        out << n << " row(s) updated.\n";
        return {n != 0, false};
    }
    if (p.take("DELETE")) {
        p.expect("FROM");
        string name = p.name();
        Table& table = db.table(name);
        p.expect("WHERE");
        Filter filter = p.filter(table);
        p.finish();
        if (details) { details->statement = "DELETE"; details->table = name; describeAccess(*details, table, filter); }
        AccessStats stats;
        size_t n = table.erase(filter, details ? &stats : nullptr);
        if (details) { details->rowCount = n; details->indexProbes = stats.indexProbes; details->rowsScanned = stats.rowVisits; }
        out << n << " row(s) deleted.\n";
        return {n != 0, false};
    }
    if (p.take("SHOW")) {
        p.expect("TABLES"); p.finish();
        if (details) {
            details->statement = "SHOW"; details->columns = {"table", "rows"};
            details->rowCount = db.tables().size();
            for (const auto& [name, t] : db.tables()) {
                if (details->rows.size() == 500) { details->truncated = true; break; }
                details->rows.push_back({name, Integer(t.rows().size())});
            }
        }
        for (const auto& entry : db.tables()) out << entry.first << '\n';
        out << db.tables().size() << " table(s).\n";
        return {};
    }
    if (p.take("DESCRIBE")) {
        Table& table = db.table(p.name()); p.finish();
        if (details) {
            details->statement = "DESCRIBE"; details->columns = {"column", "type", "primary_key"};
            details->rowCount = table.columns().size();
            for (size_t i = 0; i < table.columns().size(); ++i) {
                const auto& c = table.columns()[i];
                if (details->rows.size() == 500) { details->truncated = true; break; }
                details->rows.push_back({c.name, string(c.type == Type::Int ? "INT" : "TEXT"), string(i == 0 ? "YES" : "NO")});
            }
        }
        for (size_t i = 0; i < table.columns().size(); ++i) {
            const Column& c = table.columns()[i];
            out << c.name << '\t' << (c.type == Type::Int ? "INT" : "TEXT")
                << (i == 0 ? " PRIMARY KEY" : "") << '\n';
        }
        return {};
    }
    if (p.take("HELP")) { p.finish(); if (details) details->statement = "HELP"; printHelp(out); return {}; }
    if (p.take("EXIT") || p.take("QUIT")) { p.finish(); return {false, true}; }
    throw runtime_error("Unknown command. Type HELP for examples.");
}

} // namespace minidb
