// EECS 348 - MySQL Facade (ChatGPT-generated; adapted from supplied Assignment 7 queries).
// Build with: g++ -std=c++17 Assignment8.cpp -o assignment8 -lmysqlcppconn
#include <iostream>
#include <iomanip>
#include <string>
#include <vector>
#include <memory>
#include <fstream>
#include <stdexcept>
#include <mysql_driver.h>
#include <mysql_connection.h>
#include <cppconn/statement.h>
#include <cppconn/resultset.h>
#include <cppconn/resultset_metadata.h>
#include <cppconn/exception.h>

using namespace std;

class MySQLFacade {
private:
    unique_ptr<sql::Connection> connection;

    void printResults(sql::ResultSet& results) {
        auto* metadata = results.getMetaData();
        unsigned int columns = metadata->getColumnCount();
        for (unsigned int i = 1; i <= columns; ++i)
            cout << (i == 1 ? "" : " | ") << metadata->getColumnLabel(i);
        cout << '\n';
        size_t rows = 0;
        while (results.next()) {
            for (unsigned int i = 1; i <= columns; ++i) {
                if (i != 1) cout << " | ";
                if (results.isNull(i)) cout << "NULL";
                else cout << results.getString(i);
            }
            cout << '\n';
            ++rows;
        }
        cout << '(' << rows << " row(s))\n\n";
    }

public:
    // Construction connects to the server. RAII closes the connection on destruction.
    MySQLFacade(const string& username, const string& password, const string& schema) {
        auto* driver = sql::mysql::get_mysql_driver_instance();
        connection.reset(driver->connect("tcp://mysql.eecs.ku.edu:3306", username, password));
        connection->setSchema(schema);
    }

    // The only public database operation. execute() reports whether a result set exists.
    void sqlCommand(std::string command) {
        unique_ptr<sql::Statement> statement(connection->createStatement());
        if (statement->execute(command)) {
            unique_ptr<sql::ResultSet> results(statement->getResultSet());
            if (results) printResults(*results);
        }
    }
};

// CSV reader: handles quoted fields, escaped double quotes, embedded commas,
// CRLF line endings and embedded line breaks. A record is read at a time.
class CsvReader {
private:
    ifstream input;
public:
    explicit CsvReader(const string& filename) : input(filename, ios::binary) {
        if (!input) throw runtime_error("Cannot open " + filename);
    }
    bool read(vector<string>& fields) {
        fields.clear();
        string field;
        bool quoted = false, closed = false, started = false;
        char c;
        while (input.get(c)) {
            started = true;
            if (quoted) {
                if (c == '"') {
                    if (input.peek() == '"') { input.get(c); field += '"'; }
                    else { quoted = false; closed = true; }
                } else field += c;
            } else if (c == ',') {
                fields.push_back(field); field.clear(); closed = false;
            } else if (c == '\n' || c == '\r') {
                if (c == '\r' && input.peek() == '\n') input.get(c);
                fields.push_back(field);
                return true;
            } else if (c == '"' && field.empty() && !closed) {
                quoted = true;
            } else {
                if (closed || c == '"') throw runtime_error("Invalid CSV quoting");
                field += c;
            }
        }
        if (input.bad()) throw runtime_error("CSV read error");
        if (quoted) throw runtime_error("Unclosed CSV quote");
        if (!started) return false;
        fields.push_back(field);
        return true;
    }
};

class Assignment8 {
private:
    MySQLFacade& database;
    string dataDirectory;

    // CSV convention: \\N represents SQL NULL. All other fields are represented
    // as SQL string literals; MySQL converts numeric/date fields to column types.
    // Hex encoding handles backslashes safely regardless of the server's SQL mode.
    static string sqlValue(const string& value) {
        if (value == "\\N") return "NULL";
        if (value.find('\\') != string::npos || value.find('\0') != string::npos) {
            const char* hex = "0123456789ABCDEF";
            string result = "X'";
            for (unsigned char c : value) {
                result += hex[c >> 4]; result += hex[c & 15];
            }
            return result + "'";
        }
        string result = "'";
        for (char c : value) {
            result += c;
            if (c == '\'') result += '\'';
        }
        return result + "'";
    }

    struct Table {
        string name, file, ddl;
        vector<string> columns;
    };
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

    void createTables() {
        // The assignment requires the exact unsuffixed table names.
        for (auto it = tables.rbegin(); it != tables.rend(); ++it)
            database.sqlCommand("DROP TABLE IF EXISTS " + it->name);
        for (const auto& table : tables)
            database.sqlCommand(table.ddl);
    }

    void loadTable(const Table& table) {
        CsvReader csv(dataDirectory + "/" + table.file);
        vector<string> row;
        if (!csv.read(row) || row != table.columns)
            throw runtime_error("Unexpected CSV header in " + table.file);

        string prefix = "INSERT INTO " + table.name + " (";
        for (size_t i = 0; i < table.columns.size(); ++i) {
            if (i) prefix += ", ";
            prefix += table.columns[i];
        }
        prefix += ") VALUES ";
        string command = prefix;
        size_t count = 0, batch = 0;
        while (csv.read(row)) {
            if (row.size() != table.columns.size())
                throw runtime_error("Wrong field count in " + table.file +
                                    " at record " + to_string(count + 2));
            string tuple = "(";
            for (size_t i = 0; i < row.size(); ++i) {
                if (i) tuple += ", ";
                tuple += sqlValue(row[i]);
            }
            tuple += ")";
            if (batch) command += ", ";
            command += tuple;
            ++count; ++batch;
            // Bounded batches reduce server requests without loading the entire file.
            if (batch == 100 || command.size() >= 65536) {
                database.sqlCommand(command);
                command = prefix; batch = 0;
            }
        }
        if (batch) database.sqlCommand(command);
        cout << "Loaded " << count << " rows into " << table.name << '\n';
    }

    void populateTables() {
        database.sqlCommand("START TRANSACTION");
        try {
            for (const auto& table : tables) loadTable(table);
            database.sqlCommand("COMMIT");
        } catch (...) {
            try { database.sqlCommand("ROLLBACK"); } catch (...) {}
            throw;
        }
    }

    // Prints the query number and description before displaying its results.
    void runNumberedQuery(int number, const string &description,
                          const string &query)
    {
        cout << number << ". " << description << endl;
        database.sqlCommand(query);
    }

    // Runs all twelve queries in the order required by the assignment.
    void runRequiredQueries()
    {
        runNumberedQuery(1,
            "Retrieve all student information for those whose major is 'IS'.",
            "SELECT * FROM Student WHERE StdMajor = 'IS'");

        runNumberedQuery(2,
            "Retrieve student numbers of students enrolled in more than two courses.",
            "SELECT StdNo FROM Enrollment GROUP BY StdNo HAVING COUNT(*) > 2");

        runNumberedQuery(3,
            "List professors hired for more than 15 years as of 2025 (hired in 2010 or earlier).",
            "SELECT FacFirstName, FacLastName FROM Faculty "
            "WHERE FacRank = 'PROF' AND FacHireDate <= '2010-12-31'");

        runNumberedQuery(4,
            "Retrieve all course numbers offered in Summer 2020.",
            "SELECT DISTINCT CourseNo FROM Offering "
            "WHERE OffTerm = 'SUMMER' AND OffYear = 2020");

        runNumberedQuery(5,
            "List professors who live in ZIP code 98114.",
            "SELECT FacFirstName, FacLastName FROM Faculty "
            "WHERE FacRank = 'PROF' AND FacZipCode LIKE '98114%'");

        runNumberedQuery(6,
            "Retrieve the second-highest GPA from the Student table.",
            "SELECT MAX(StdGPA) AS SecondHighestGPA FROM Student "
            "WHERE StdGPA < (SELECT MAX(StdGPA) FROM Student)");

        runNumberedQuery(7,
            "Retrieve names of individuals appearing in both Student and Faculty.",
            "SELECT DISTINCT s.StdFirstName AS FirstName, s.StdLastName AS LastName "
            "FROM Student s INNER JOIN Faculty f "
            "ON s.StdFirstName = f.FacFirstName AND s.StdLastName = f.FacLastName");

        runNumberedQuery(8,
            "Retrieve student number, first name, last name, and number of selected courses.",
            "SELECT s.StdNo, s.StdFirstName, s.StdLastName, "
            "COUNT(e.OfferNo) AS SelectedCourses "
            "FROM Student s LEFT JOIN Enrollment e ON s.StdNo = e.StdNo "
            "GROUP BY s.StdNo, s.StdFirstName, s.StdLastName");

        runNumberedQuery(9,
            "Retrieve names and salaries of the three highest-paid professors.",
            "SELECT FacFirstName, FacLastName, FacSalary FROM Faculty "
            "WHERE FacRank = 'PROF' ORDER BY FacSalary DESC LIMIT 3");

        cout << "10. Insert Alice Smith and display the updated Student table."
             << endl;
        database.sqlCommand(
            "INSERT INTO Student "
            "(StdNo, StdFirstName, StdLastName, StdCity, StdState, StdZip, "
            "StdMajor, StdClass, StdGPA) "
            "VALUES ('888-88-8888','ALICE','SMITH','TOPEKA','KS',"
            "'66610-1234','CS','JR',3.85)");
        database.sqlCommand("SELECT * FROM Student");

        runNumberedQuery(11,
            "Retrieve all students who do not have any enrollment records.",
            "SELECT s.* FROM Student s "
            "WHERE NOT EXISTS (SELECT 1 FROM Enrollment e "
            "WHERE e.StdNo = s.StdNo)");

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
        // Check the input files before executing any destructive DDL.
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
    string directory = argc > 1 ? argv[1] : ".";
    cout << "EECS MySQL username: "; getline(cin, username);
    cout << "EECS MySQL password (visible while typing): "; getline(cin, password);
    cout << "Existing database name [" << username << "]: "; getline(cin, schema);
    if (schema.empty()) schema = username;
    if (username.empty() || password.empty() || schema.empty()) {
        cerr << "Username, password and database are required.\n";
        return 1;
    }
    cout << "WARNING: This replaces Course, Faculty, Student, Offering and Enrollment in "
         << schema << ". Type YES to continue: ";
    getline(cin, confirmation);
    if (confirmation != "YES") { cout << "Cancelled.\n"; return 0; }
    try {
        MySQLFacade database(username, password, schema);
        Assignment8 assignment(database, directory);
        assignment.run();
    } catch (const sql::SQLException& error) {
        cerr << "MySQL error: " << error.what() << " (" << error.getErrorCode()
             << ", SQLState " << error.getSQLState() << ")\n";
        return 1;
    } catch (const exception& error) {
        cerr << "Program error: " << error.what() << '\n';
        return 1;
    }
    cout << "Assignment 8 completed successfully.\n";
    return 0;
}
