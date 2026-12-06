#include "minidb/table.hpp"
#include "minidb/diagnostics.hpp"
#include <chrono>
#include <iomanip>
#include <iostream>
#include <random>
#include <stdexcept>
#include <utility>

namespace minidb {
using namespace std;
// Benchmark only lookup time, not parsing, disk writes or end-to-end SQL latency.
vector<BenchmarkResult> measureLookups() {
    vector<BenchmarkResult> results;
    constexpr int queries = 2000;
    for (int n : {1000, 10000, 100000}) {
        Table table({{"id", Type::Int}, {"name", Type::Text}});
        for (int i = 1; i <= n; ++i) table.insert({Integer(i), string("record")});
        mt19937 rng(42);
        uniform_int_distribution<int> dist(1, n);
        vector<Integer> keys;
        for (int i = 0; i < queries; ++i) keys.push_back(dist(rng));
        auto measure = [&](bool indexed) {
            Integer checksum = 0;
            auto start = chrono::steady_clock::now();
            for (Integer key : keys) {
                const Row* row = indexed ? table.indexedLookup(key) : table.linearLookup(key);
                if (row) checksum += get<Integer>((*row)[0]);
            }
            double ms = chrono::duration<double, milli>(chrono::steady_clock::now() - start).count();
            return make_pair(ms, checksum);
        };
        auto linear = measure(false);
        auto indexed = measure(true);
        if (linear.second != indexed.second) throw runtime_error("Benchmark lookup mismatch");
        results.push_back({n, queries, linear.first, indexed.first});
    }
    return results;
}
void benchmark() {
    cout << "Rows\tLinear (ms)\tIndexed (ms)\tSpeedup\n";
    for (const auto& r : measureLookups()) {
        cout << r.rows << '\t' << fixed << setprecision(3) << r.linearMs << "\t\t" << r.indexedMs
             << "\t\t" << (r.indexedMs > 0 ? r.linearMs / r.indexedMs : 0) << "x\n";
    }
    cout << "Each row count uses 2000 identical random successful lookups. Times vary by machine.\n";
}

} // namespace minidb
