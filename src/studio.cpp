#include "minidb/studio.hpp"
#include "minidb/query.hpp"
#include "minidb/diagnostics.hpp"
#include <chrono>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace minidb {
using namespace std;
using Clock = chrono::steady_clock;
namespace {
string json(const string& s) {
    ostringstream out;
    out << '"';
    const char* hex = "0123456789abcdef";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') out << '\\' << char(c);
        else if (c < 32) out << "\\u00" << hex[c >> 4] << hex[c & 15];
        else out << char(c);
    }
    out << '"';
    return out.str();
}
int digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    throw runtime_error("Invalid worker request");
}
string unhex(const string& s) {
    if (s.size() % 2 || s.size() > 32768) throw runtime_error("Invalid query size");
    string result;
    for (size_t i = 0; i < s.size(); i += 2) result += char(digit(s[i])*16+digit(s[i+1]));
    return result;
}
double ms(Clock::time_point start) { return chrono::duration<double, milli>(Clock::now()-start).count(); }
string catalog(const Database& db) {
    ostringstream o; o << "{\"ok\":true,\"tables\":[";
    bool first = true;
    for (const auto& [name, t] : db.tables()) {
        if (!first) o << ',';
        first = false;
        o << "{\"name\":" << json(name) << ",\"rows\":" << t.rows().size() << ",\"columns\":[";
        for (size_t i=0;i<t.columns().size();++i) {
            if(i) o << ',';
            const auto& c=t.columns()[i];
            o << "{\"name\":" << json(c.name) << ",\"type\":" << json(c.type==Type::Int?"INT":"TEXT")
              << ",\"primaryKey\":" << (i==0?"true":"false") << '}';
        }
        o << "]}";
    }
    o << "]}"; return o.str();
}
string resultJson(const QueryDetails& d, const string& msg, double execution, double save, bool changed) {
    ostringstream o; o << setprecision(10) << "{\"ok\":true,\"statement\":" << json(d.statement)
      << ",\"table\":" << json(d.table) << ",\"message\":" << json(msg)
      << ",\"accessMethod\":" << json(d.accessMethod) << ",\"reason\":" << json(d.reason)
      << ",\"rowCount\":" << d.rowCount << ",\"tableRows\":" << d.tableRows << ",\"rowsScanned\":" << d.rowsScanned
      << ",\"indexProbes\":" << d.indexProbes << ",\"executionMs\":" << execution << ",\"saveMs\":" << save
      << ",\"changed\":" << (changed?"true":"false") << ",\"explained\":" << (d.explained?"true":"false")
      << ",\"truncated\":" << (d.truncated?"true":"false") << ",\"columns\":[";
    for(size_t i=0;i<d.columns.size();++i) { if(i) o << ','; o << json(d.columns[i]); }
    o << "],\"rows\":[";
    for(size_t i=0;i<d.rows.size();++i) {
        if(i) o << ',';
        o << '[';
        for(size_t j=0;j<d.rows[i].size();++j) { if(j) o << ','; o << json(display(d.rows[i][j])); }
        o << ']';
    }
    o << "]}"; return o.str();
}
string benchJson() {
    ostringstream o; o << setprecision(10) << "{\"ok\":true,\"results\":[";
    bool first=true;
    for(const auto& r: measureLookups()) {
        if(!first) o << ',';
        first=false;
        o << "{\"rows\":" << r.rows << ",\"lookups\":" << r.lookups << ",\"linearMs\":" << r.linearMs
          << ",\"indexedMs\":" << r.indexedMs << ",\"speedup\":" << (r.indexedMs>0?r.linearMs/r.indexedMs:0) << '}';
    }
    o << "]}"; return o.str();
}
void seed(Database& db, const filesystem::path& path) {
    db.create("students", {{"id",Type::Int},{"name",Type::Text},{"age",Type::Int},{"department",Type::Text}});
    auto& t=db.table("students");
    const vector<string> names={"Rahul","Priya","Arjun","Meera","Kiran","Neha","Rohan","Sneha","Ananya","Vikram","Aditi","Dev"};
    const vector<string> depts={"IT","AI","IT","ECE","AI","IT","ECE","AI","IT","ECE","AI","IT"};
    for(size_t i=0;i<names.size();++i) t.insert({Integer(i+1),names[i],Integer(19+i%4),depts[i]});
    db.create("courses", {{"code",Type::Int},{"title",Type::Text}});
    db.table("courses").insert({Integer(101),string("Database Systems")});
    db.table("courses").insert({Integer(102),string("Data Structures")});
    db.save(path);
}
} // namespace
int studioWorker(const filesystem::path& path) {
    Database db;
    if (filesystem::exists(path)) db.load(path); else seed(db,path);
    string request;
    // One request and one JSON response per line. SQL is hex-encoded by the HTTP bridge.
    while (getline(cin,request)) {
        string response;
        if(request=="S") response=catalog(db);
        else if(request=="B") response=benchJson();
        else if(!request.empty() && request[0]=='Q') {
            QueryDetails d;
            ostringstream text;
            Result result;
            auto start=Clock::now();
            try {
                result=execute(db,unhex(request.substr(1)),text,&d);
                if(result.exit) throw runtime_error("EXIT is only available in the terminal. Close Studio in your browser instead.");
            } catch(const runtime_error& e) {
                cout << "{\"ok\":false,\"error\":" << json(e.what()) << "}" << endl;
                continue;
            }
            double execution=ms(start), save=0;
            if(result.changed) {
                // If saving fails, terminate the worker; never report an unsaved mutation as success.
                auto saveStart=Clock::now(); db.save(path); save=ms(saveStart);
            }
            response=resultJson(d,text.str(),execution,save,result.changed);
        } else response="{\"ok\":false,\"error\":\"Unknown worker request\"}";
        cout << response << endl;
    }
    return 0;
}
} // namespace minidb
