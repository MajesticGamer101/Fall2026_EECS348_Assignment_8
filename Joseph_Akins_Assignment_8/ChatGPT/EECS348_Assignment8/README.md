# EECS 348 — MySQL Facade

## Files
- `Assignment8_chatgpt.cpp`: initial ChatGPT version, inserting one row at a time.
- `Assignment8.cpp`: revised ChatGPT version, using bounded batches and an import transaction.
- Five CSV files converted from the provided SQL scripts. Each has a header; `\N` means SQL NULL. Student columns are reordered to match the assignment schema.
- `comparison_notes.md`: comparison scaffold and observed results. A second independent GenAI response must still be obtained.

## Compile and run on cycle
From the directory containing the source and the five CSVs:

```sh
g++ -std=c++17 -Wall -Wextra Assignment8.cpp -o assignment8 -lmysqlcppconn
./assignment8
```

If CSV files are in another directory, use `./assignment8 /path/to/csvs`.
Enter the KU EECS MySQL username and password; the password is visible as you type. Enter the existing assigned schema, or press Enter to use your username as schema. The host is `tcp://mysql.eecs.ku.edu:3306`, taken from the supplied Assignment 7 source. Use the designated assignment database only. **Typing YES drops and recreates Course, Faculty, Student, Offering and Enrollment. Existing data in those tables will be lost.** The import transaction does not undo MySQL DDL. Do not run against a database containing tables you need to preserve.

If the connector headers or library are not found, use the course-provided include/library locations (or contact the course staff). The `-lmysqlcppconn` flag is for the classic Connector/C++ API, not the X DevAPI.

## Validation performed
- Both versions compiled with C++17 and warnings enabled against a minimal mock of the connector interface. This checks C++ syntax and application logic, not compatibility with the actual connector.
- Both applications were run using the mock to capture their exact SQL. These statements were then executed in SQLite (only `START TRANSACTION` was translated to `BEGIN TRANSACTION`). Both produced identical results for all 12 numbered operations.
- All 75 imported rows were compared to the supplied SQL scripts and matched, including SQL NULLs and ZIP codes.
- The actual Connector/C++ build was attempted, but `mysql_driver.h` is unavailable in this environment. A real MySQL build and live server execution are still required. SQLite results are not a substitute for MySQL integration testing.

## Expected results with supplied data
Initial rows: Course 7, Faculty 6, Student 11, Offering 13, Enrollment 38.

| Query | Expected result |
|---|---|
| 1 | 6 IS students |
| 2 | 9 student numbers |
| 3 | Victoria Emmanuel and Nicki Macon |
| 4 | IS320 (once) |
| 5 | 0 rows (no faculty with rank PROF in ZIP 98114) |
| 6 | 3.80 |
| 7 | Cristopher Colan |
| 8 | 11 students and course counts |
| 9 | Victoria Emmanuel ($120000) and Nicki Macon ($65000); only two rank PROF records |
| 10 | Alice Smith added; 12 students |
| 11 | Alice Smith |
| 12 | Bob Norbert updated to OVERLAND PARK, KS, 66210; 12 students |

The wording, 2025/2010 date cutoff, rank filter and mutation values are from the uploaded Assignment 7 implementation. Query 7 retains the name-based join in that source; if the instructor intended matching unique person IDs instead, revise it accordingly. The original assignment instructions were not separately supplied; the uploaded PDF is the prior assignment write-up.
