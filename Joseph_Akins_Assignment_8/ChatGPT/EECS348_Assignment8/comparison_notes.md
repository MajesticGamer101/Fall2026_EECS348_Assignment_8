# GenAI code comparison — working notes

## 3a–d: Models, access, prompt and code
- ChatGPT: accessed through the ChatGPT website. The initial output is `Assignment8_chatgpt.cpp`.
- Second independent GenAI: to be completed after obtaining a response from Gemini or Claude. Record the actual service and access method.
- Prompt: save the original assignment prompt you provided to ChatGPT and submit exactly the same text and original attachments to the second model. If you make changes to the prompt, use the changed prompt for both models and save the resulting original outputs.
- Include both actual generated C++ files in the submission. Do not describe the revised ChatGPT implementation as output from a second model.

## 3e: Comparison evidence

| Criterion | ChatGPT initial | Second GenAI |
|---|---|---|
| Correctness | One public operational method, handles SELECT and non-result commands, reads all five CSVs, preserves 12 queries; mock/SQLite tests passed. Real MySQL not tested. | Inspect and test independently. |
| Execution time | 75 import INSERT calls, plus one for Alice. One per input row. SQL operations are delegated to the DB. | Count database requests; time comparable runs. |
| Space complexity | Import auxiliary memory O(L), where L is the maximum record/command length. It prints one result row at a time, but the connector may buffer results. | Inspect CSV and result storage, including connector buffering. |
| Maintainability | Separate facade, CSV reader and assignment workflow; centralized table metadata; RAII. | Examine interface, duplication, error handling, ownership and organization. |

Do not claim actual runtime measurements: none were obtained on MySQL. Measure both with the same data, server and settings, several times; report the median and whether setup and output are included. The lecture was not provided, so adapt these categories to its particular rubric.

## 3f: Selection
Provisional choice: ChatGPT's initial implementation, because it has the required narrow database interface, separates CSV parsing from database access, and preserves the supplied queries. The actual comparative choice is pending evaluation of the second model.

## 3g: Improvements implemented in Assignment8.cpp
- Correctness: Added a transaction around data loading to roll back partial inserts if a load fails (assuming transactional tables such as InnoDB). MySQL DDL remains outside the transaction. Input file/header checks, field count checks, SQL literal escaping, NULL handling, and explicit reset consent are retained from the initial version.
- Execution time: Group inserts into batches of at most 100 rows, with a flush when the SQL command reaches 64 KiB. A single very large record can exceed that threshold. On the supplied data the number of import INSERT commands drops from 75 to 5 (93.3% fewer), excluding the Alice insertion. Two transaction commands are added. This reduces database round trips, but is not a measured speedup.
- Space complexity: Stream one CSV record at a time and retain only one batch. For B rows of at most L bytes, auxiliary import memory increases from O(L) to O(BL), but B is capped at 100 and the program does not accumulate the entire CSV. With fixed batch size, both are O(L) with respect to number of records. Query printing avoids additional result copies, but the MySQL connector may buffer results internally.
- Maintainability: Batch logic is localized in loadTable(); transaction logic is in populateTables(). The facade signature and 12 queries remain unchanged. No additional public database operations were introduced.

## 4–5: Modifications, compilation and debugging
The revised source contains the batch and transaction changes. See README.md for compile instructions, expected outputs and actual testing limitations. Both programs were compiled against mock headers and SQL was replayed in SQLite, where results agreed. Actual Connector/C++ compilation failed because the connector header is absent here; compile and test on cycle before claiming successful MySQL integration.
