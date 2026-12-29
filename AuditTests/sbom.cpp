#include <algorithm>
#include <array>
#include <cctype>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace std;
using Row = array<string, 6>;

static string escape(const string &value) {
    string result;
    for (unsigned char c : value) {
        if (isalnum(c) || string("-._~").find(c) != string::npos)
            result += c;
        else {
            constexpr char hex[] = "0123456789ABCDEF";
            result += '%';
            result += hex[c >> 4];
            result += hex[c & 15];
        }
    }
    return result;
}

static string quote(const string &value) {
    string result = "\"";
    for (unsigned char c : value) {
        if (c < 32 || c >= 127) throw runtime_error("Invalid inventory field");
        if (c == '"' || c == '\\') result += '\\';
        result += c;
    }
    return result + '"';
}

static void emitPackage(const string &url, const vector<Row> &rows) {
    const auto &first = rows.front();
    cout << "    {\n"
            "      \"type\": \"library\",\n"
            "      \"bom-ref\": " << quote(url) << ",\n"
            "      \"name\": " << quote(first[2].substr(0, first[2].find(':'))) << ",\n"
            "      \"version\": " << quote(first[3]) << ",\n"
            "      \"purl\": " << quote(url) << ",\n"
            "      \"components\": [\n";
    for (const auto &row : rows) {
        if (&row != &first) cout << ",\n";
        cout << "        {\n"
                "          \"type\": \"file\",\n"
                "          \"name\": " << quote(row[0]) << ",\n"
                "          \"hashes\": [\n"
                "            {\n"
                "              \"alg\": \"SHA-256\",\n"
                "              \"content\": " << quote(row[1]) << "\n"
                "            }\n"
                "          ]\n"
                "        }";
    }
    cout << "\n      ],\n"
            "      \"properties\": [\n"
            "        {\n"
            "          \"name\": \"debian:source\",\n"
            "          \"value\": " << quote(first[4]) << "\n"
            "        },\n"
            "        {\n"
            "          \"name\": \"debian:source-version\",\n"
            "          \"value\": " << quote(first[5]) << "\n"
            "        }\n"
            "      ]\n"
            "    }";
}

int main() try {
    string line;
    if (!getline(cin, line) || line != "library,sha256,package,version,source,source_version")
        throw runtime_error("Invalid inventory header");
    map<string, vector<Row>> packages;
    set<pair<string,string>> files;
    while (getline(cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        istringstream input(line);
        Row row;
        for (auto &field : row)
            if (!getline(input, field, ',') || field.empty())
                throw runtime_error("Incomplete inventory row");
        if (!input.eof() || row[1].size() != 64 || row[1].find_first_not_of("0123456789abcdef") != string::npos)
            throw runtime_error("Invalid inventory row");
        auto colon = row[2].find(':');
        string url = "pkg:deb/debian/" + escape(row[2].substr(0, colon)) + "@" + escape(row[3]);
        if (colon != string::npos) url += "?arch=" + escape(row[2].substr(colon + 1));
        if (!files.emplace(url, row[0]).second) throw runtime_error("Duplicate library");
        packages[url].push_back(row);
    }
    if (packages.empty() || cin.bad()) throw runtime_error("Empty or unreadable inventory");
    cout << R"({
  "bomFormat": "CycloneDX",
  "specVersion": "1.6",
  "version": 1,
  "metadata": {
    "component": {
      "type": "application",
      "name": "Carbonatite",
      "description": "Linux loader inventory only. Excludes late-loaded plugins and build tools."
    }
  },
  "components": [
)";
    for (const auto &[url, rows] : packages) {
        if (url != packages.begin()->first) cout << ",\n";
        emitPackage(url, rows);
    }
    cout << R"(
  ],
  "compositions": [
    {
      "aggregate": "incomplete"
    }
  ]
}
)";
    return cout ? 0 : 1;
} catch (const exception &error) {
    cerr << error.what() << '\n';
    return 1;
}
