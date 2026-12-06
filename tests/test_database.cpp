#include "minidb/query.hpp"
#include "minidb/diagnostics.hpp"
#include <chrono>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace minidb {
using namespace std;
namespace fs = std::filesystem;
// Automated checks use a temporary database, never the user's database.
int selfTest() {
    Database db;
    int passed = 0;
    auto check = [&](bool ok, const string& label) {
        if (!ok) throw runtime_error("Test failed: " + label);
        ++passed;
        cout << "PASS: " << label << '\n';
    };
    auto run = [&](const string& query) {
        ostringstream out; execute(db, query, out); return out.str();
    };
    auto rejects = [&](const string& query) {
        try { run(query); return false; } catch (const runtime_error&) { return true; }
    };
    run("create table students (id int primary key, name text, age int);");
    run("CREATE TABLE courses (code INT, title TEXT);");
    check(db.tables().size() == 2, "Multiple tables and case-insensitive commands");
    run("INSERT INTO students VALUES (1, 'Rahul', 21);");
    run("INSERT INTO students VALUES (2, 'O''Brien, Jr.', 20);");
    run("INSERT INTO students VALUES (3, 'Arjun', 21);");
    run("INSERT INTO students VALUES (4, 'Meera', 19);");
    check(db.table("students").rows().size() == 4, "Insert records");
    check(rejects("INSERT INTO students VALUES (1, 'Duplicate', 30);"), "Reject duplicate primary key");
    check(rejects("INSERT INTO students VALUES (5, 'Wrong', '21');"), "Reject type mismatch");
    check(rejects("INSERT INTO students VALUES (5, 'Too few');"), "Reject wrong value count");
    check(rejects("INSERT INTO students VALUES (5, 'Broken, 21);"), "Reject unclosed quote");
    check(rejects("INSERT INTO students VALUES (5, 'Extra', 20); garbage"), "Reject trailing syntax before mutation");
    check(rejects("CREATE TABLE bad (id TEXT);"), "Require integer primary key");
    check(rejects("CREATE TABLE bad (id INT, id TEXT);"), "Reject duplicate column names");
    check(run("SELECT * FROM STUDENTS WHERE id = 2;").find("O'Brien, Jr.") != string::npos, "Indexed lookup and quoted text");
    check(run("SELECT * FROM students WHERE id = 999;").find("0 row(s)") != string::npos, "Missing key");
    check(run("SELECT * FROM students WHERE age = 21;").find("2 row(s)") != string::npos, "Non-key filtering");
    run("UPDATE students SET age = 22 WHERE id = 2;");
    check(get<Integer>((*db.table("students").indexedLookup(2))[2]) == 22, "Update record");
    check(rejects("UPDATE students SET id = 99 WHERE id = 2;"), "Reject primary-key update");
    run("DELETE FROM students WHERE id = 1;");
    check(!db.table("students").indexedLookup(1) && db.table("students").indexedLookup(4), "Swap-delete repairs index");
    run("DELETE FROM students WHERE age = 21;");
    check(!db.table("students").indexedLookup(3) && db.table("students").rows().size() == 2, "Non-key delete");
    check(run("DELETE FROM students WHERE id = 999;").find("0 row(s)") != string::npos, "Delete missing key");
    check(rejects("DELETE FROM students;"), "Require WHERE for delete");
    check(rejects("SELECT * FROM missing;"), "Reject unknown table");
    check(rejects("SELECT * FROM students WHERE missing = 1;"), "Reject unknown column");
    run("INSERT INTO courses VALUES (10, 'C++');");
    check(run("SELECT * FROM courses;").find("C++") != string::npos, "Independent table schemas");
    fs::path dir = fs::temp_directory_path() / ("minidb-test-" + to_string(chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(dir)) throw runtime_error("Cannot create test directory");
    struct Cleanup { fs::path dir; ~Cleanup() { error_code ec; fs::remove_all(dir, ec); } } cleanup{dir};
    fs::path path = dir / "test.db";
    db.save(path);
    run("INSERT INTO courses VALUES (11, 'DBMS');");
    db.save(path);
    Database restored; restored.load(path);
    check(restored.tables().size() == 2 && restored.table("courses").indexedLookup(11), "Snapshot replacement and reload");
    const Row* row = restored.table("students").indexedLookup(2);
    check(row && get<string>((*row)[1]) == "O'Brien, Jr." && get<Integer>((*row)[2]) == 22, "Persistence and rebuilt index");
    check(!restored.table("students").indexedLookup(1) && !restored.table("students").indexedLookup(3), "Deleted rows stay deleted");
    cout << '\n' << passed << " tests passed.\n";
    return 0;
}

} // namespace minidb
