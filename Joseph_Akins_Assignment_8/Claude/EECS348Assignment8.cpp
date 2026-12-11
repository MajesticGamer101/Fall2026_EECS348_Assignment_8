/*
Program Name: EECS 348 Assignment 8
Brief Description: Implements a Facade for the MySQL RDBMS with a single method,
                   sqlCommand(std::string). Uses the Facade to create five tables,
                   populate them from CSV files, and run the Assignment 7 queries.
Inputs: MySQL username/password; course.csv, enrollment.csv, faculty.csv,
        offering.csv, student.csv (in the working directory)
Outputs: Query descriptions and result tables
Build:  g++ -std=c++17 -o EECS348Assignment8 EECS348Assignment8.cpp -lmysqlcppconn
*/
#include <iostream>
#include <iomanip>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <memory>
#include <stdexcept>
#include <mysql_driver.h>
#include <mysql_connection.h>
#include <cppconn/statement.h>
#include <cppconn/resultset.h>
#include <cppconn/resultset_metadata.h>
#include <cppconn/exception.h>

using namespace std;

// ---------------------------------------------------------------------------
// MySQLFacade: hides the driver, connection, statement, and result-set details
// of MySQL Connector/C++ behind ONE public method, sqlCommand().
// ---------------------------------------------------------------------------
class MySQLFacade
{
public:
    // Stores connection settings; the connection itself is opened on the
    // first call to sqlCommand() so the Facade fully owns connecting.
    MySQLFacade(const string &host, const string &username,
                const string &password, const string &schema)
        : host(host), username(username), password(password), schema(schema) {}

    // Executes any SQL command (CREATE, DROP, INSERT, UPDATE, DELETE, SELECT).
    // If the command produces a result set, it is printed as a table.
    // Throws sql::SQLException on failure.
    void sqlCommand(const string &command)
    {
        connectIfNeeded();
        unique_ptr<sql::Statement> statement(connection->createStatement());

        // execute() returns true only when the command produced a result set,
        // so SELECTs and non-SELECTs share one code path.
        if (statement->execute(command))
        {
            unique_ptr<sql::ResultSet> results(statement->getResultSet());
            printResults(results.get());
        }
    }

private:
    static const int COLUMN_WIDTH = 22;

    string host, username, password, schema;
    unique_ptr<sql::Connection> connection; // closed automatically on destruction

    void connectIfNeeded()
    {
        if (connection && !connection->isClosed())
            return;
        sql::mysql::MySQL_Driver *driver = sql::mysql::get_mysql_driver_instance();
        connection.reset(driver->connect(host, username, password));
        connection->setSchema(schema);
    }

    // Streams rows straight to the console (one row in memory at a time).
    static void printResults(sql::ResultSet *results)
    {
        sql::ResultSetMetaData *metadata = results->getMetaData();
        unsigned int columnCount = metadata->getColumnCount();

        for (unsigned int c = 1; c <= columnCount; c++)
            cout << left << setw(COLUMN_WIDTH) << metadata->getColumnLabel(c);
        cout << '\n';
        for (unsigned int c = 1; c <= columnCount; c++)
            cout << left << setw(COLUMN_WIDTH) << string(COLUMN_WIDTH - 2, '-');
        cout << '\n';

        size_t rowCount = 0;
        while (results->next())
        {
            for (unsigned int c = 1; c <= columnCount; c++)
                cout << left << setw(COLUMN_WIDTH)
                     << (results->isNull(c) ? string("NULL") : string(results->getString(c)));
            cout << '\n';
            rowCount++;
        }
        cout << "(" << rowCount << " row" << (rowCount == 1 ? "" : "s") << ")\n\n";
    }
};

// ---------------------------------------------------------------------------
// CSV helpers (client code of the Facade)
// ---------------------------------------------------------------------------

// Splits one CSV line into fields. Supports double-quoted fields containing
// commas and "" escapes. Strips a trailing '\r' from Windows line endings.
static vector<string> parseCsvLine(string line)
{
    if (!line.empty() && line.back() == '\r')
        line.pop_back();

    vector<string> fields;
    string field;
    bool inQuotes = false;
    for (size_t i = 0; i < line.size(); i++)
    {
        char ch = line[i];
        if (inQuotes)
        {
            if (ch == '"' && i + 1 < line.size() && line[i + 1] == '"')
            {
                field += '"';
                i++;
            }
            else if (ch == '"')
                inQuotes = false;
            else
                field += ch;
        }
        else if (ch == '"')
            inQuotes = true;
        else if (ch == ',')
        {
            fields.push_back(field);
            field.clear();
        }
        else
            field += ch;
    }
    fields.push_back(field);
    return fields;
}

// Converts a CSV field to a SQL literal. Empty field -> NULL; otherwise a
// quoted string with ' and \ escaped (MySQL converts '4' to INTEGER etc.).
static string toSqlLiteral(const string &value)
{
    if (value.empty() || value == "NULL")
        return "NULL";
    string escaped = "'";
    for (char ch : value)
    {
        if (ch == '\'' || ch == '\\')
            escaped += '\\';
        escaped += ch;
    }
    return escaped + "'";
}

// Reads <filename> (first line = column names) and inserts every row into
// <table> with a single multi-row INSERT issued through the Facade.
static void loadTableFromCsv(MySQLFacade &db, const string &table, const string &filename)
{
    ifstream file(filename);
    if (!file)
        throw runtime_error("Cannot open " + filename);

    string line;
    if (!getline(file, line))
        throw runtime_error(filename + " is empty");
    vector<string> columns = parseCsvLine(line);

    ostringstream insert;
    insert << "INSERT INTO " << table << " (";
    for (size_t i = 0; i < columns.size(); i++)
        insert << (i ? ", " : "") << columns[i];
    insert << ") VALUES ";

    size_t rowCount = 0, lineNumber = 1;
    while (getline(file, line))
    {
        lineNumber++;
        if (line.empty() || line == "\r")
            continue; // skip blank lines
        vector<string> values = parseCsvLine(line);
        if (values.size() != columns.size())
            throw runtime_error(filename + " line " + to_string(lineNumber) +
                                ": expected " + to_string(columns.size()) +
                                " fields, found " + to_string(values.size()));

        insert << (rowCount ? ", (" : "(");
        for (size_t i = 0; i < values.size(); i++)
            insert << (i ? ", " : "") << toSqlLiteral(values[i]);
        insert << ")";
        rowCount++;
    }

    if (rowCount > 0)
        db.sqlCommand(insert.str());
    cout << "Loaded " << rowCount << " rows into " << table
         << " from " << filename << '\n';
}

// Prints a numbered heading, then runs the command through the Facade.
static void runQuery(MySQLFacade &db, int number, const string &description,
                     const string &sql)
{
    cout << number << ". " << description << '\n';
    db.sqlCommand(sql);
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
int main(int argc, char *argv[])
{
    // Optional argument overrides the server (useful for local testing).
    string host = (argc > 1) ? argv[1] : "tcp://mysql.eecs.ku.edu:3306";
    string username, password;

    cout << "Enter your EECS MySQL username (348f26_ followed by your logon ID): ";
    cin >> username;
    cout << "Enter your EECS MySQL password: ";
    cin >> password;

    try
    {
        // The database name on the EECS server is the same as the username.
        MySQLFacade db(host, username, password, username);

        // ---- Create tables (drop children first so reruns work) ----
        cout << "\nCreating tables...\n";
        db.sqlCommand("DROP TABLE IF EXISTS Enrollment");
        db.sqlCommand("DROP TABLE IF EXISTS Offering");
        db.sqlCommand("DROP TABLE IF EXISTS Student");
        db.sqlCommand("DROP TABLE IF EXISTS Faculty");
        db.sqlCommand("DROP TABLE IF EXISTS Course");

        db.sqlCommand("CREATE TABLE Course (CourseNo CHAR(6), CrsDesc VARCHAR(50), "
                      "CrsUnits INTEGER, PRIMARY KEY (CourseNo))");
        db.sqlCommand("CREATE TABLE Enrollment (OfferNo INTEGER, StdNo CHAR(11), "
                      "EnrGrade DECIMAL(3,2), PRIMARY KEY (OfferNo, StdNo))");
        db.sqlCommand("CREATE TABLE Faculty (FacNo CHAR(11), FacFirstName VARCHAR(30), "
                      "FacLastName VARCHAR(30), FacCity VARCHAR(30), FacState CHAR(2), "
                      "FacDept CHAR(10), FacRank CHAR(4), FacSalary DECIMAL(10,2), "
                      "FacSupervisor CHAR(11), FacHireDate DATE, FacZipCode CHAR(10), "
                      "PRIMARY KEY (FacNo))");
        db.sqlCommand("CREATE TABLE Offering (OfferNo INTEGER, CourseNo CHAR(6), "
                      "OffTerm CHAR(6), OffYear INTEGER, OffLocation VARCHAR(30), "
                      "OffTime VARCHAR(10), FacNo CHAR(11), OffDays CHAR(6) DEFAULT 'MW', "
                      "PRIMARY KEY (OfferNo))");
        db.sqlCommand("CREATE TABLE Student (StdNo CHAR(11), StdFirstName VARCHAR(50), "
                      "StdLastName VARCHAR(50), StdCity VARCHAR(50), StdState CHAR(2), "
                      "StdZip CHAR(10), StdMajor CHAR(6), StdClass CHAR(6), "
                      "StdGPA DECIMAL(3,2) DEFAULT 0, PRIMARY KEY (StdNo))");

        // ---- Populate tables from CSV files ----
        loadTableFromCsv(db, "Course", "course.csv");
        loadTableFromCsv(db, "Enrollment", "enrollment.csv");
        loadTableFromCsv(db, "Faculty", "faculty.csv");
        loadTableFromCsv(db, "Offering", "offering.csv");
        loadTableFromCsv(db, "Student", "student.csv");
        cout << '\n';

        // ---- Assignment 7 queries ----
        runQuery(db, 1, "Retrieve all student information for those whose major is 'IS'.",
                 "SELECT * FROM Student WHERE StdMajor = 'IS'");

        runQuery(db, 2, "Retrieve student numbers of students enrolled in more than two courses.",
                 "SELECT StdNo FROM Enrollment GROUP BY StdNo HAVING COUNT(*) > 2");

        runQuery(db, 3, "List professors employed more than 15 years as of 2025 (hired in 2010 or earlier).",
                 "SELECT FacFirstName, FacLastName FROM Faculty "
                 "WHERE FacRank = 'PROF' AND FacHireDate <= '2010-12-31'");

        runQuery(db, 4, "Retrieve all course numbers offered in Summer 2020.",
                 "SELECT DISTINCT CourseNo FROM Offering "
                 "WHERE OffTerm = 'SUMMER' AND OffYear = 2020");

        runQuery(db, 5, "List professors who live in ZIP code 98114.",
                 "SELECT FacFirstName, FacLastName FROM Faculty "
                 "WHERE FacRank = 'PROF' AND FacZipCode LIKE '98114%'");

        runQuery(db, 6, "Retrieve the second-highest GPA from the Student table.",
                 "SELECT MAX(StdGPA) AS SecondHighestGPA FROM Student "
                 "WHERE StdGPA < (SELECT MAX(StdGPA) FROM Student)");

        runQuery(db, 7, "Retrieve names of individuals appearing in both Student and Faculty.",
                 "SELECT DISTINCT s.StdFirstName AS FirstName, s.StdLastName AS LastName "
                 "FROM Student s INNER JOIN Faculty f "
                 "ON s.StdFirstName = f.FacFirstName AND s.StdLastName = f.FacLastName");

        runQuery(db, 8, "Retrieve student number, first name, last name, and number of selected courses.",
                 "SELECT s.StdNo, s.StdFirstName, s.StdLastName, COUNT(e.OfferNo) AS SelectedCourses "
                 "FROM Student s LEFT JOIN Enrollment e ON s.StdNo = e.StdNo "
                 "GROUP BY s.StdNo, s.StdFirstName, s.StdLastName");

        runQuery(db, 9, "Retrieve names and salaries of the three highest-paid professors.",
                 "SELECT FacFirstName, FacLastName, FacSalary FROM Faculty "
                 "WHERE FacRank = 'PROF' ORDER BY FacSalary DESC LIMIT 3");

        runQuery(db, 10, "Insert Alice Smith into the Student table.",
                 "INSERT INTO Student (StdNo, StdFirstName, StdLastName, StdCity, StdState, "
                 "StdZip, StdMajor, StdClass, StdGPA) VALUES ('888-88-8888', 'ALICE', 'SMITH', "
                 "'TOPEKA', 'KS', '66610-1234', 'CS', 'JR', 3.85)");
        cout << "Updated Student table:\n";
        db.sqlCommand("SELECT * FROM Student");

        runQuery(db, 11, "Retrieve all students who do not have any enrollment records.",
                 "SELECT s.* FROM Student s WHERE NOT EXISTS "
                 "(SELECT 1 FROM Enrollment e WHERE e.StdNo = s.StdNo)");

        runQuery(db, 12, "Update Bob Norbert's city and ZIP code.",
                 "UPDATE Student SET StdCity = 'OVERLAND PARK', StdState = 'KS', "
                 "StdZip = '66210' WHERE StdFirstName = 'BOB' AND StdLastName = 'NORBERT'");
        cout << "Updated Student table:\n";
        db.sqlCommand("SELECT * FROM Student");
    }
    catch (sql::SQLException &error)
    {
        cerr << "MySQL error: " << error.what()
             << " (code " << error.getErrorCode()
             << ", SQLState " << error.getSQLState() << ")\n";
        return 1;
    }
    catch (exception &error)
    {
        cerr << "Program error: " << error.what() << '\n';
        return 1;
    }

    cout << "Assignment 8 completed successfully.\n";
    return 0;
}
