/*
Program Name: EECS 348 Assignment 8
Author: Joseph Akins
Creation Date: December 10, 2026

Description: Implements a MySQL Facade with a single sqlCommand
method to create five tables, import CSV records, and execute the twelve
SQL queries from Assignment 7.

Inputs: EECS MySQL username, password, database name, confirmation,
optional CSV directory, and the files course.csv, faculty.csv,
student.csv, offering.csv, and enrollment.csv.

Output: Table import counts, numbered SQL query results, updated student
records, completion messages, and error messages when applicable.

Build (EECS cycle server): Connector/C++ (mysql_driver.h) is not installed
there, so this program uses the MySQL C API and is compiled with:
  g++ Assignment8.cpp -o Assignment8.exe $(mysql_config --cflags --libs)

Collaborators / Referenced Student Work:
- Lillian Bailey: Assignment 7 source code used as a reference for
  SQL queries, database connection, and result display logic.

Other Sources:
- OpenAI ChatGPT: Generated the initial Facade implementation, CSV
  conversion and processing logic, and subsequent program improvements.
- Anthropic Claude: Converted the Facade from MySQL Connector/C++ to the
  MySQL C API (mysql.h) and added the MySQLError class, suggested treating
  blank CSV fields as SQL NULL (sqlValue), and was used to create the UML
  class diagrams and the white-box statement coverage test plan.
- EECS 348 assignment instructions and supplied SQL data files:
  Table definitions and initial records for the five CSV files.
*/
#include <iostream>
#include <iomanip>
#include <string>
#include <vector>
#include <memory>
#include <fstream>
#include <stdexcept>
// Modified by Joseph Akins (with Anthropic Claude): the Facade now uses the
// MySQL C API (mysql.h) instead of MySQL Connector/C++, because the
// Connector/C++ headers (mysql_driver.h, cppconn/...) are not installed on
// the EECS cycle servers. The public interface, sqlCommand(std::string), and
// everything outside the Facade are unchanged.
#include <mysql.h>

using namespace std;

// Thrown by the Facade when the MySQL server reports an error. It carries
// the same details the program printed before: message, error code, SQLSTATE.
// Authored by Anthropic Claude for the C API conversion.
class MySQLError : public runtime_error {
private:
    unsigned int code;   // MySQL numeric error code (e.g. 1045 = access denied)
    string sqlState;     // five-character SQLSTATE (e.g. "28000")
public:
    MySQLError(const string& message, unsigned int errorCode, const string& state)
        : runtime_error(message), code(errorCode), sqlState(state) {}
    unsigned int getErrorCode() const { return code; }
    const string& getSQLState() const { return sqlState; }
};

// The Facade is the single point of contact between this program and the
// MySQL server. The rest of the program never touches connections or
// result sets directly; it only hands SQL text to sqlCommand.
// Rewritten for the MySQL C API by Anthropic Claude; structure and
// printResults layout adapted from the ChatGPT version.
class MySQLFacade {
private:
    // Handle for the one connection this Facade owns. It is opened in the
    // constructor and closed in the destructor, so it can never leak.
    MYSQL* connection;

    // Builds a MySQLError from the connection's most recent error.
    MySQLError lastError() const {
        return MySQLError(mysql_error(connection), mysql_errno(connection),
                          mysql_sqlstate(connection));
    }

    // Result-display logic adapted from Lillian Bailey's Assignment 7
    // displayResults method. Rows are fetched from the server one at a
    // time (mysql_use_result), so only the current row is held in memory.
    void printResults(MYSQL_RES* results) {
        // The field list describes the shape of the result, so the same
        // method can print any query without knowing its columns ahead of time.
        unsigned int columns = mysql_num_fields(results);
        MYSQL_FIELD* fields = mysql_fetch_fields(results);

        // Print the column labels (aliases such as SecondHighestGPA are
        // returned as the field name) as a header row.
        for (unsigned int i = 0; i < columns; ++i)
            cout << (i == 0 ? "" : " | ") << fields[i].name;
        cout << '\n';

        // mysql_fetch_row returns the next row, or NULL when there are no
        // more rows. A NULL column pointer means the value is SQL NULL, which
        // is printed explicitly so it is not confused with an empty string.
        size_t rows = 0;
        MYSQL_ROW row;
        while ((row = mysql_fetch_row(results)) != nullptr) {
            unsigned long* lengths = mysql_fetch_lengths(results);
            for (unsigned int i = 0; i < columns; ++i) {
                if (i != 0) cout << " | ";
                if (row[i] == nullptr) cout << "NULL";
                else cout << string(row[i], lengths[i]);
            }
            cout << '\n';
            ++rows;
        }
        // mysql_fetch_row also returns NULL if the connection fails part way
        // through, so check for an error before reporting success.
        if (mysql_errno(connection) != 0) throw lastError();
        // The row count makes empty results obvious instead of printing nothing.
        cout << '(' << rows << " row(s))\n\n";
    }

public:
    // Connection logic adapted from Lillian Bailey's Assignment 7.
    // Connects to the KU EECS MySQL server and selects the user's database,
    // so every later command runs against the correct schema.
    MySQLFacade(const string& username, const string& password, const string& schema) {
        // mysql_init allocates the handle; it only fails if memory runs out.
        connection = mysql_init(nullptr);
        if (connection == nullptr) throw runtime_error("mysql_init failed (out of memory)");
        // Host, user, password, database and port, matching the old
        // tcp://mysql.eecs.ku.edu:3306 connection string.
        if (mysql_real_connect(connection, "mysql.eecs.ku.edu", username.c_str(),
                               password.c_str(), schema.c_str(), 3306, nullptr, 0) == nullptr) {
            MySQLError error = lastError();   // copy the message before closing
            mysql_close(connection);          // a destructor will not run, so close here
            throw error;
        }
    }

    // Closes the connection automatically when the Facade goes out of scope,
    // even if an exception is thrown.
    ~MySQLFacade() { mysql_close(connection); }

    // The Facade owns a raw connection handle, so copying it would close the
    // same connection twice. Copying is therefore disabled.
    MySQLFacade(const MySQLFacade&) = delete;
    MySQLFacade& operator=(const MySQLFacade&) = delete;

    // Every SQL command in the program goes through this one method, whether
    // it creates tables, inserts rows, updates data, or retrieves results.
    void sqlCommand(std::string command) {
        // Send the command to the server; the length is passed explicitly so
        // the text may safely contain any character.
        if (mysql_real_query(connection, command.data(), command.size()) != 0)
            throw lastError();

        // A command that returns rows (e.g. SELECT) has a result set; commands
        // like INSERT or CREATE TABLE have none and simply finish here.
        MYSQL_RES* results = mysql_use_result(connection);
        if (results != nullptr) {
            // unique_ptr with mysql_free_result frees the result set on every
            // path out of this block, including when printResults throws.
            unique_ptr<MYSQL_RES, void (*)(MYSQL_RES*)> guard(results, mysql_free_result);
            printResults(results);
        } else if (mysql_field_count(connection) != 0) {
            // The command should have returned rows but the result could not
            // be read, which means an error occurred.
            throw lastError();
        }
    }
};

// Reads a CSV file one record at a time. Handles quoted fields, doubled
// quotes ("") inside quoted fields, commas and line breaks inside quotes,
// and both LF and CRLF line endings.
class CsvReader {
private:
    ifstream input;
public:
    // Opens the file in binary mode so CRLF line endings are seen as-is and
    // handled by read(). Fails immediately if the file cannot be opened, so
    // a missing file is reported before any database work begins.
    explicit CsvReader(const string& filename) : input(filename, ios::binary) {
        if (!input) throw runtime_error("Cannot open " + filename);
    }

    // Fills 'fields' with the next record. Returns false once the end of the
    // file is reached with no more data.
    bool read(vector<string>& fields) {
        fields.clear();
        string field;
        // quoted:  currently inside a "..." field, so commas/newlines are data.
        // closed:  a quoted field just ended; only a comma or newline may follow.
        // started: at least one character was read for this record.
        bool quoted = false, closed = false, started = false;
        char c;

        // Reads character by character so the parser can tell where each
        // field and record ends, even when separators appear inside quotes.
        while (input.get(c)) {
            started = true;
            if (quoted) {
                // Inside quotes, "" stands for a literal quote character;
                // a single " ends the quoted field.
                if (c == '"') {
                    if (input.peek() == '"') { input.get(c); field += '"'; }
                    else { quoted = false; closed = true; }
                } else field += c;
            } else if (c == ',') {
                // A comma outside quotes ends the current field.
                fields.push_back(field); field.clear(); closed = false;
            } else if (c == '\n' || c == '\r') {
                // A line break outside quotes ends the record. A CRLF pair is
                // consumed together so it does not produce an empty record.
                if (c == '\r' && input.peek() == '\n') input.get(c);
                fields.push_back(field);
                return true;
            } else if (c == '"' && field.empty() && !closed) {
                // A quote at the very start of a field opens a quoted field.
                quoted = true;
            } else {
                // Text after a closing quote, or a stray quote in the middle
                // of an unquoted field, means the file is malformed.
                if (closed || c == '"') throw runtime_error("Invalid CSV quoting");
                field += c;
            }
        }
        // Reached end of file: report I/O failures and unterminated quotes
        // rather than silently importing partial data.
        if (input.bad()) throw runtime_error("CSV read error");
        if (quoted) throw runtime_error("Unclosed CSV quote");
        if (!started) return false;
        // The last record may not end with a newline; keep it anyway.
        fields.push_back(field);
        return true;
    }
};

// Drives the assignment: validates the CSV files, rebuilds the five tables,
// imports the data, and runs the twelve queries, all through the Facade.
class Assignment8 {
private:
    // A reference, not a copy: the Facade owns the single connection and
    // this class only borrows it.
    MySQLFacade& database;
    string dataDirectory;

    // Turns one CSV field into text that can be placed safely inside an
    // INSERT statement.
    // CSV convention: \N represents SQL NULL. All other fields are represented
    // as SQL string literals; MySQL converts numeric/date fields to column types.
    // Hex encoding handles backslashes safely regardless of the server's SQL mode.
    static string sqlValue(const string& value) {
        // Modified by Joseph Akins: empty CSV fields are also treated as SQL NULL,
        // so the loader accepts both \N and blank-field NULL conventions.
        if (value == "\\N" || value.empty()) return "NULL";

        // Values containing a backslash or null byte are written as a hex
        // literal (X'...') so MySQL cannot interpret them as escape sequences.
        if (value.find('\\') != string::npos || value.find('\0') != string::npos) {
            const char* hex = "0123456789ABCDEF";
            string result = "X'";
            for (unsigned char c : value) {
                result += hex[c >> 4]; result += hex[c & 15];
            }
            return result + "'";
        }

        // Otherwise wrap the value in single quotes, doubling any embedded
        // single quote (O'Brien -> 'O''Brien') so it cannot end the string early.
        string result = "'";
        for (char c : value) {
            result += c;
            if (c == '\'') result += '\'';
        }
        return result + "'";
    }

    // Holds everything needed to build and fill one table: its name, its
    // CSV file, its CREATE TABLE statement, and the expected column order.
    // This lets one loop handle all five tables instead of five separate methods.
    struct Table {
        string name, file, ddl;
        vector<string> columns;
    };

    // Listed so that referenced tables (Course, Faculty, Student) come before
    // the tables whose columns refer to them (Offering, Enrollment).
    const vector<Table> tables = {
        {"Course", "course.csv",
         "CREATE TABLE Course (CourseNo CHAR(6), CrsDesc VARCHAR(50), CrsUnits INTEGER, PRIMARY KEY (CourseNo))",
         {"CourseNo", "CrsDesc", "CrsUnits"}},
        {"Faculty", "faculty.csv",
         "CREATE TABLE Faculty (FacNo CHAR(11), FacFirstName VARCHAR(30), FacLastName VARCHAR(30), FacCity VARCHAR(30),FacState CHAR(2), FacDept CHAR(10), FacRank CHAR(4), FacSalary DECIMAL(10,2), FacSupervisor CHAR(11), FacHireDate DATE, FacZipCode CHAR(10), PRIMARY KEY (FacNo))",
         {"FacNo", "FacFirstName", "FacLastName", "FacCity", "FacState", "FacDept", "FacRank", "FacSalary", "FacSupervisor", "FacHireDate", "FacZipCode"}},
        {"Student", "student.csv",
         "CREATE TABLE Student (StdNo CHAR(11), StdFirstName VARCHAR(50), StdLastName VARCHAR(50), StdCity VARCHAR(50), StdState CHAR(2), StdZip CHAR(10), StdMajor CHAR(6), StdClass CHAR(6), StdGPA DECIMAL(3,2) DEFAULT 0, PRIMARY KEY (StdNo))",
         {"StdNo", "StdFirstName", "StdLastName", "StdCity", "StdState", "StdZip", "StdMajor", "StdClass", "StdGPA"}},
        {"Offering", "offering.csv",
         "CREATE TABLE Offering (OfferNo INTEGER, CourseNo CHAR(6), OffTerm CHAR(6), OffYear INTEGER, OffLocation VARCHAR(30), OffTime VARCHAR(10), FacNo CHAR(11), OffDays CHAR(6) DEFAULT 'MW', PRIMARY KEY (OfferNo))",
         {"OfferNo", "CourseNo", "OffTerm", "OffYear", "OffLocation", "OffTime", "FacNo", "OffDays"}},
        {"Enrollment", "enrollment.csv",
         "CREATE TABLE Enrollment (OfferNo INTEGER, StdNo CHAR(11), EnrGrade DECIMAL(3,2), PRIMARY KEY (OfferNo, StdNo))",
         {"OfferNo", "StdNo", "EnrGrade"}},
    };

    // Table setup follows the supplied assignment definitions and the
    // drop-and-recreate approach in Lillian Bailey's Assignment 7.
    void createTables() {
        // The assignment requires the exact unsuffixed table names.
        // Existing tables are dropped first so rerunning the program starts
        // clean instead of failing on duplicate primary keys. Dropping in
        // reverse order removes the referring tables first, which would
        // matter if foreign key constraints were ever added.
        for (auto it = tables.rbegin(); it != tables.rend(); ++it)
            database.sqlCommand("DROP TABLE IF EXISTS " + it->name);

        // Rebuild each table from the CREATE TABLE statement stored with it.
        for (const auto& table : tables)
            database.sqlCommand(table.ddl);
    }

    // Imports one CSV file into its table.
    void loadTable(const Table& table) {
        CsvReader csv(dataDirectory + "/" + table.file);
        vector<string> row;

        // The first record must be a header that matches the expected
        // columns exactly, so values are never inserted into the wrong columns.
        if (!csv.read(row) || row != table.columns)
            throw runtime_error("Unexpected CSV header in " + table.file);

        // Build the fixed start of the INSERT once, e.g.
        // "INSERT INTO Course (CourseNo, CrsDesc, CrsUnits) VALUES ".
        string prefix = "INSERT INTO " + table.name + " (";
        for (size_t i = 0; i < table.columns.size(); ++i) {
            if (i) prefix += ", ";
            prefix += table.columns[i];
        }
        prefix += ") VALUES ";

        string command = prefix;
        // count: total records imported, reported when the table is done.
        // batch: records in the INSERT currently being built.
        size_t count = 0, batch = 0;
        while (csv.read(row)) {
            // Every record must have one value per column; the reported
            // record number adds 2 to count for the header and 1-based numbering.
            if (row.size() != table.columns.size())
                throw runtime_error("Wrong field count in " + table.file +
                                    " at record " + to_string(count + 2));

            // Convert the record into a SQL tuple such as ('C1', 'Intro', 3).
            string tuple = "(";
            for (size_t i = 0; i < row.size(); ++i) {
                if (i) tuple += ", ";
                tuple += sqlValue(row[i]);
            }
            tuple += ")";

            // Append the tuple to the current multi-row INSERT rather than
            // sending a separate INSERT for every record.
            if (batch) command += ", ";
            command += tuple;
            ++count; ++batch;

            // Send the batch once it holds 100 rows or reaches 64 KB. This
            // cuts the number of round trips to the server while keeping
            // each statement small, instead of loading the whole file at once.
            if (batch == 100 || command.size() >= 65536) {
                database.sqlCommand(command);
                command = prefix; batch = 0;
            }
        }
        // Send whatever rows are left over from the final partial batch.
        if (batch) database.sqlCommand(command);
        cout << "Loaded " << count << " rows into " << table.name << '\n';
    }

    // Imports all five CSV files as a single all-or-nothing operation.
    void populateTables() {
        // Start a transaction so no inserted rows become permanent until
        // every file has been imported successfully.
        database.sqlCommand("START TRANSACTION");
        try {
            for (const auto& table : tables) loadTable(table);
            // All five files loaded: make the inserted rows permanent.
            database.sqlCommand("COMMIT");
        } catch (...) {
            // Any failure undoes the uncommitted inserts so the tables are not
            // left half-filled. The ROLLBACK is wrapped in its own try so a
            // failure there (e.g. a lost connection) does not hide the original
            // error, which is then rethrown to main.
            try { database.sqlCommand("ROLLBACK"); } catch (...) {}
            throw;
        }
    }

    // Adapted from Lillian Bailey's Assignment 7 runNumberedQuery method.
    // The SQL command is now passed to the Facade instead of displayResults.
    void runNumberedQuery(int number, const string &description,
                          const string &query)
    {
        cout << number << ". " << description << endl;
        database.sqlCommand(query);
    }

    // The twelve SQL queries and associated descriptions below are adapted
    // from Lillian Bailey's EECS 348 Assignment 7. Table names no longer
    // have the 7 suffix, and execution is routed through the MySQL Facade.
    void runRequiredQueries()
    {
        // WHERE keeps only the rows whose major is exactly 'IS'.
        runNumberedQuery(1,
            "Retrieve all student information for those whose major is 'IS'.",
            "SELECT * FROM Student WHERE StdMajor = 'IS'");

        // GROUP BY puts each student's enrollment rows together; HAVING then
        // filters those groups, keeping students with more than two rows.
        // (WHERE cannot be used here because it runs before grouping.)
        runNumberedQuery(2,
            "Retrieve student numbers of students enrolled in more than two courses.",
            "SELECT StdNo FROM Enrollment GROUP BY StdNo HAVING COUNT(*) > 2");

        // Two conditions must both hold: the faculty member has the rank
        // PROF, and was hired on or before the last day of 2010.
        runNumberedQuery(3,
            "List professors hired for more than 15 years as of 2025 (hired in 2010 or earlier).",
            "SELECT FacFirstName, FacLastName FROM Faculty "
            "WHERE FacRank = 'PROF' AND FacHireDate <= '2010-12-31'");

        // A course can have several offerings in the same term, so DISTINCT
        // lists each course number only once.
        runNumberedQuery(4,
            "Retrieve all course numbers offered in Summer 2020.",
            "SELECT DISTINCT CourseNo FROM Offering "
            "WHERE OffTerm = 'SUMMER' AND OffYear = 2020");

        // ZIP codes may be stored in ZIP+4 form (98114-1332), so LIKE with
        // the % wildcard matches any ZIP code that starts with 98114.
        runNumberedQuery(5,
            "List professors who live in ZIP code 98114.",
            "SELECT FacFirstName, FacLastName FROM Faculty "
            "WHERE FacRank = 'PROF' AND FacZipCode LIKE '98114%'");

        // The subquery finds the highest GPA overall; the outer query then
        // takes the largest GPA strictly below it, which is the second highest
        // (ties for first place are skipped correctly).
        runNumberedQuery(6,
            "Retrieve the second-highest GPA from the Student table.",
            "SELECT MAX(StdGPA) AS SecondHighestGPA FROM Student "
            "WHERE StdGPA < (SELECT MAX(StdGPA) FROM Student)");

        // An INNER JOIN on both first and last name keeps only people whose
        // full name appears in both tables. DISTINCT removes repeats if the
        // same name matches more than one row.
        runNumberedQuery(7,
            "Retrieve names of individuals appearing in both Student and Faculty.",
            "SELECT DISTINCT s.StdFirstName AS FirstName, s.StdLastName AS LastName "
            "FROM Student s INNER JOIN Faculty f "
            "ON s.StdFirstName = f.FacFirstName AND s.StdLastName = f.FacLastName");

        // A LEFT JOIN keeps every student, even those with no enrollments.
        // COUNT(e.OfferNo) counts only matched rows, so those students show 0
        // rather than 1 (which COUNT(*) would give).
        runNumberedQuery(8,
            "Retrieve student number, first name, last name, and number of selected courses.",
            "SELECT s.StdNo, s.StdFirstName, s.StdLastName, "
            "COUNT(e.OfferNo) AS SelectedCourses "
            "FROM Student s LEFT JOIN Enrollment e ON s.StdNo = e.StdNo "
            "GROUP BY s.StdNo, s.StdFirstName, s.StdLastName");

        // ORDER BY ... DESC puts the highest salaries first, and LIMIT 3
        // keeps only the top three professors.
        runNumberedQuery(9,
            "Retrieve names and salaries of the three highest-paid professors.",
            "SELECT FacFirstName, FacLastName, FacSalary FROM Faculty "
            "WHERE FacRank = 'PROF' ORDER BY FacSalary DESC LIMIT 3");

        // Query 10 is two commands: an INSERT that adds Alice Smith (it
        // produces no result set, so nothing prints), followed by a SELECT
        // that shows the Student table with the new row.
        cout << "10. Insert Alice Smith and display the updated Student table."
             << endl;
        database.sqlCommand(
            "INSERT INTO Student "
            "(StdNo, StdFirstName, StdLastName, StdCity, StdState, StdZip, "
            "StdMajor, StdClass, StdGPA) "
            "VALUES ('888-88-8888','ALICE','SMITH','TOPEKA','KS',"
            "'66610-1234','CS','JR',3.85)");
        database.sqlCommand("SELECT * FROM Student");

        // For each student, the subquery looks for any enrollment with that
        // student's number. NOT EXISTS keeps the student only when none is found.
        runNumberedQuery(11,
            "Retrieve all students who do not have any enrollment records.",
            "SELECT s.* FROM Student s "
            "WHERE NOT EXISTS (SELECT 1 FROM Enrollment e "
            "WHERE e.StdNo = s.StdNo)");

        // UPDATE changes Bob Norbert's city, state, and ZIP in place. The
        // WHERE clause limits the change to his row; without it every
        // student would be updated. The SELECT then shows the result.
        cout << "12. Update Bob Norbert's city and ZIP code and display the "
             << "updated Student table." << endl;
        database.sqlCommand(
            "UPDATE Student SET StdCity = 'OVERLAND PARK', "
            "StdState = 'KS', StdZip = '66210' "
            "WHERE StdFirstName = 'BOB' AND StdLastName = 'NORBERT'");
        database.sqlCommand("SELECT * FROM Student");
    }

public:
    Assignment8(MySQLFacade& db, const string& directory)
        : database(db), dataDirectory(directory) {}

    void run() {
        // Check every CSV file's header before anything is dropped. If a file
        // is missing or wrong, the program stops while the existing tables
        // are still intact. (DROP/CREATE TABLE cannot be rolled back.)
        for (const auto& table : tables) {
            CsvReader csv(dataDirectory + "/" + table.file);
            vector<string> header;
            if (!csv.read(header) || header != table.columns)
                throw runtime_error("Unexpected CSV header in " + table.file);
        }
        createTables();
        populateTables();
        cout << "\nAll tables populated. Running Assignment 7 queries.\n\n";
        runRequiredQueries();
    }
};

int main(int argc, char* argv[]) {
    string username, password, schema, confirmation;
    // The CSV folder can be given on the command line; otherwise the
    // current directory is used.
    string directory = argc > 1 ? argv[1] : ".";
    cout << "EECS MySQL username: "; getline(cin, username);
    cout << "EECS MySQL password (visible while typing): "; getline(cin, password);
    cout << "Existing database name [" << username << "]: "; getline(cin, schema);
    // On the EECS server each user's database is normally named after the
    // username, so pressing Enter accepts that as the default.
    if (schema.empty()) schema = username;
    if (username.empty() || password.empty() || schema.empty()) {
        cerr << "Username, password and database are required.\n";
        return 1;
    }
    // The program drops and recreates five tables, so it asks for explicit
    // confirmation before changing anything.
    cout << "WARNING: This replaces Course, Faculty, Student, Offering and Enrollment in "
         << schema << ". Type YES to continue: ";
    getline(cin, confirmation);
    if (confirmation != "YES") { cout << "Cancelled.\n"; return 0; }
    try {
        MySQLFacade database(username, password, schema);
        Assignment8 assignment(database, directory);
        assignment.run();
    } catch (const MySQLError& error) {
        // Database errors (bad login, SQL syntax, constraint violations)
        // are reported with MySQL's message, numeric error code, and
        // SQLSTATE so the cause can be identified.
        cerr << "MySQL error: " << error.what() << " (" << error.getErrorCode()
             << ", SQLState " << error.getSQLState() << ")\n";
        return 1;
    } catch (const exception& error) {
        // Everything else, such as a missing CSV file or malformed CSV data.
        // This handler comes second because MySQLError is itself derived
        // from std::exception and would otherwise be caught here.
        cerr << "Program error: " << error.what() << '\n';
        return 1;
    }
    cout << "Assignment 8 completed successfully.\n";
    return 0;
}
