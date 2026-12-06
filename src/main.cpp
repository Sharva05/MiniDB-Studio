#include "minidb/query.hpp"
#include "minidb/diagnostics.hpp"
#include "minidb/studio.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>

using namespace std;
using namespace minidb;
namespace fs = std::filesystem;
int main(int argc, char* argv[]) {
    try {
        if (argc == 3 && string(argv[1]) == "--studio") return studioWorker(argv[2]);
        if (argc == 2 && string(argv[1]) == "--test") return selfTest();
        if (argc == 2 && string(argv[1]) == "--benchmark") { benchmark(); return 0; }
        if (argc > 2 || (argc == 2 && string(argv[1]).rfind("--", 0) == 0)) {
            cerr << "Usage: minidb [database-file | --test | --benchmark]\n";
            return 1;
        }
        fs::path path = argc == 2 ? argv[1] : "minidb.db";
        Database db;
        db.load(path);
        cout << "MiniDB | C++17 | Type HELP for commands.\nDatabase: " << path.string() << '\n';
        string line;
        while (cout << "minidb> " && getline(cin, line)) {
            ostringstream response;
            Result result;
            try { result = execute(db, line, response); }
            catch (const runtime_error& e) { cout << "Error: " << e.what() << '\n'; continue; }
            // Do not report success until the snapshot has been saved.
            // On a storage failure, terminate rather than continue with divergent memory/disk state.
            if (result.changed) db.save(path);
            cout << response.str();
            if (result.exit) break;
        }
        return 0;
    } catch (const exception& e) {
        cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
}
