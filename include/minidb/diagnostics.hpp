#pragma once
#include <vector>
namespace minidb {
struct BenchmarkResult { int rows; int lookups; double linearMs; double indexedMs; };
std::vector<BenchmarkResult> measureLookups();
int selfTest();
void benchmark();
} // namespace minidb
