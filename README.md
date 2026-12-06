# MiniDB Studio

![C++](https://img.shields.io/badge/C%2B%2B-17-blue)
![Python](https://img.shields.io/badge/Python-3.9%2B-green)
![Platform](https://img.shields.io/badge/Platform-macOS%20%7C%20Linux-lightgrey)
![Tests](https://img.shields.io/badge/Engine%20Tests-24%20checks-brightgreen)

**Lightweight SQL-like database engine and interactive query performance workbench.**

MiniDB is an educational C++17 database engine with a browser-based workspace. It implements its own tokenizer, parser, record storage, hash-based primary-key index, and file persistence. It does not use SQLite, Oracle Database or another database server internally.

## Key features

- Browser-based SQL-like query editor and live schema explorer.
- Custom C++ parser, CRUD operations, typed schemas and primary-key constraints.
- Hash-indexed lookups, full scans, and rule-based `EXPLAIN SELECT` plans.
- Query execution time, row visits, index probes and separate snapshot-write timing.
- Persistent snapshots, CSV export, live benchmarks and automated correctness checks.

## Application Preview

### Primary-Key Indexed Lookup

A primary-key equality query returns one record using the hash index.

![Primary-key indexed lookup](docs/screenshots/indexed-query.jpg)

### Full Table Scan

Filtering by a non-indexed column visits all 12 initial student records and returns four matches.

![Full table scan](docs/screenshots/full-scan.jpg)

### Query Execution Plan

EXPLAIN identifies the hash-index access path without executing the SELECT.

![Query execution plan](docs/screenshots/execution-plan.jpg)

## Quick start (macOS)

Requirements: Apple Command Line Tools (modern Clang with C++17 integer `from_chars` support), Make, Python 3.9+ and a browser. No npm, pip packages, API keys, or external database required.

```sh
clang++ --version
python3 --version
make CXX=clang++
make test
make studio-test
make studio
```

If Clang is missing, install Apple's Command Line Tools with `xcode-select --install`. If Python 3 is missing, install it before running Studio. Open **http://127.0.0.1:8765** in your browser and leave the Terminal running. Stop the server with Ctrl+C. If the port is already occupied, use `python3 studio/server.py --port 8766` and open the address printed by the server.

Studio creates `studio.db` with 12 example students and two courses on the first launch only. Subsequent launches restore changes. It uses a separate database file from the original CLI (`minidb.db`), so it will not overwrite your existing CLI data. Back up snapshots before experimenting. Do not open the same database file in two MiniDB processes or two Studio servers.

## Try the workbench

1. Click **Primary-key lookup** and **Run query** (or press Cmd/Ctrl+Enter).
2. The result is Priya (id 2). Inspect the hash index path: one index probe and one row visit.
3. Click **Non-key filter**, then **Run query**. On the initial demo, the engine examines all 12 rows and returns four students in the AI department.
4. Click **Explain plan** to inspect the planned path without executing the SELECT.
5. Click **Run benchmark** to measure the C++ engine's index and scan performance using independent synthetic tables. No changes are made to your database.
6. Try creating your own table, inserting, updating, deleting and restarting Studio. Export the displayed result rows to CSV if desired.

```sql
SELECT * FROM students WHERE id = 2;
SELECT * FROM students WHERE department = 'AI';
EXPLAIN SELECT * FROM students WHERE id = 2;
CREATE TABLE employees (id INT PRIMARY KEY, name TEXT, salary INT);
INSERT INTO employees VALUES (1, 'Alex', 65000);
UPDATE employees SET salary = 70000 WHERE id = 1;
SELECT * FROM employees;
DELETE FROM employees WHERE id = 1;
SHOW TABLES;
DESCRIBE employees;
```

Execute one statement at a time. The CREATE example assumes the employees table does not already exist.

## Architecture

```text
Browser (HTML/CSS/JavaScript)
        | HTTP + JSON, localhost only
Python standard-library HTTP bridge
        | serialized requests / persistent subprocess
C++17 MiniDB worker
        | tokenizer -> parser -> executor
        | database catalog -> Table
        |                   |-> vector<Row>
        |                   |-> unordered_map<key, row position>
        +-> snapshot storage (file)
```

Python only serves the static interface and transports requests to the engine. C++ performs SQL parsing, type validation, filtering, indexing, CRUD, persistence and benchmarking. The worker keeps tables in memory for its lifetime. Requests are serialized; the engine does not implement concurrent transactions. The HTTP bridge accepts local same-origin requests only and is not intended for exposure to the internet.

| Module                  | Responsibility                                                                        |
| ----------------------- | ------------------------------------------------------------------------------------- |
| `include/minidb/`       | C++ interfaces and data structures                                                    |
| `src/types.cpp`         | INT/TEXT and conversion utilities                                                     |
| `src/query.cpp`         | SQL tokenization, parsing, execution and rule-based access plans                      |
| `src/table.cpp`         | Vector storage, hash index, CRUD, access counters and swap-delete                     |
| `src/database.cpp`      | Table catalog                                                                         |
| `src/storage.cpp`       | Snapshot serialization and index reconstruction                                       |
| `src/main.cpp`          | CLI entry point                                                                       |
| `src/studio.cpp`        | Persistent worker and structured JSON responses                                       |
| `studio/server.py`      | Local HTTP API bridge                                                                 |
| `studio/web/`           | Responsive SQL editor, schema explorer, metrics, query plan, benchmark and CSV export |
| `benchmarks/lookup.cpp` | Timed comparison of lookup strategies                                                 |
| `tests/`                | C++ correctness checks and HTTP integration test                                      |

## What the metrics mean

- **Engine time**: tokenizer, parser, query execution and construction of the structured result; excludes snapshot writes, JSON serialization and HTTP transfer.
- **Snapshot write**: separately measured time to serialize and replace the snapshot after a successful mutation.
- **Row visits**: counted in the predicate/access-selection path, not all CPU or memory operations. An indexed miss visits zero rows but still performs one logical index probe. A scan visits every row. Internal hash bucket comparisons, mutation maintenance and serialization are not counted.
- **Execution plan**: a rule-based decision, not a cost-based optimizer. Equality on the first integer column uses a hash index. Other filters and SELECT without a WHERE clause perform a full scan. EXPLAIN validates and describes the SELECT but does not run it.
- **Rows**: total matches/affected rows. The browser displays and exports at most 500 rows per result, clearly marked when truncated. CSV export neutralizes common spreadsheet formula prefixes. Integers are transported as strings to preserve 64-bit precision in JavaScript.

## CLI and build alternatives

The original CLI remains available with its existing commands, and now supports EXPLAIN SELECT.

```sh
./minidb
./minidb demo.db < examples/demo.sql
make benchmark
```

Use a fresh `demo.db` for the example script. To use CMake (optional):

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
python3 studio/server.py --binary build/minidb
```

## Testing and benchmarking

```sh
make test         # 24 original engine correctness checks
make studio-test  # end-to-end HTTP + C++ worker integration test with multiple subtests
make benchmark    # actual measured lookup timings
```

The integration suite checks demo initialization, static asset delivery, indexed reads and misses, full scans, non-executing EXPLAIN, CRUD, quoted/UTF-8 text, exact 64-bit integers, invalid requests, metadata, benchmarks and persistence on restart. Tests use temporary snapshots. No user database is touched.

The benchmark measures 2,000 identical random successful primary-key lookups in each of three datasets: 1,000, 10,000 and 100,000 rows. The key sequence is seeded, and linear/indexed results are checked against each other via a checksum. It excludes SQL parsing, disk I/O, HTTP, and index construction; it is not a measurement of whole-database speed. Timing varies with CPU, compiler, caching and load. The UI displays live values, not hardcoded metrics.

### Measured performance (macOS)

The following values are from a recorded MiniDB Studio benchmark on a MacBook Air. Each dataset uses 2,000 identical random successful primary-key lookups.

| Records | Linear scan (ms) | Hash index (ms) | Observed speedup |
| ---: | ---: | ---: | ---: |
| 1,000 | 2.160 | 0.036 | 59.3x |
| 10,000 | 24.578 | 0.055 | 449.6x |
| 100,000 | 106.434 | 0.058 | 1844.3x |

Times are rounded for display; the application calculates speedups using unrounded timings. These measurements are for in-memory lookups only, not end-to-end SQL execution. A different run on the same machine produced approximately 1479.8x at 100,000 rows, illustrating timing variability. The hash index requires additional memory and maintenance on writes.

![Repeat benchmark run](docs/screenshots/benchmark-repeat.jpg)

## Complexity

| In-memory operation                 | Average time   | Worst case |
| ----------------------------------- | -------------- | ---------- |
| Primary-key lookup                  | O(1)           | O(n)       |
| Linear scan / non-key filter        | O(n)           | O(n)       |
| Insert                              | Amortized O(1) | O(n)       |
| Delete by primary key (swap-delete) | O(1)           | O(n)       |

Assumes bounded column count/value size and excludes disk persistence. The index adds O(n) memory. Swap-delete repairs the index entry of the moved last row and can change row order. Every successful mutation rewrites the full snapshot, so end-to-end write cost is linear in serialized database size regardless of the in-memory lookup cost.

## Scope and limitations

MiniDB supports a deliberately small SQL-like grammar: CREATE TABLE, INSERT, SELECT \*, UPDATE (one SET), DELETE, SHOW TABLES, DESCRIBE, HELP, and EXPLAIN SELECT. The first column is an immutable signed 64-bit integer primary key; other columns are INT or TEXT. Text must use single quotes (double apostrophes to escape them). WHERE supports only one equality condition. UPDATE and DELETE require WHERE. There are no joins, NULLs, aggregations, ORDER BY, SQL transactions, B+ trees, cost-based optimization, AI query generation, authentication, or multi-process locking. All tables fit in memory. Snapshot replacement does not use fsync or a write-ahead log and is not guaranteed power-loss safe. A snapshot-write failure terminates the worker rather than reporting an unpersisted change as successful. Use disposable learning data only. Never expose this server publicly.

## Verification status

- Clean Clang build, all 24 C++ engine correctness checks, and the HTTP integration suite passed again on the packaged source in the Linux development environment.
- Browser interface manually exercised on macOS: indexed SELECT, non-key full scan, EXPLAIN and live benchmark visualizations (see screenshots above).
- The included GitHub Actions workflow configures Linux and macOS builds and tests. Hosted CI results have not yet been verified.

## Interview discussion

Be ready to explain why primary-key equality can use hashing, why non-key filters scan, how index entries remain correct after deletion, how snapshots restore data, and the difference between engine time and lookup-only benchmark time. Describe which code you wrote, reviewed, tested, or changed with AI assistance accurately. This is a learning project, not a production database or an Oracle product.
