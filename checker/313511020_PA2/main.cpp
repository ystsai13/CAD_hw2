#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <sstream>
#include <iomanip>

using namespace std;

// --- 工具類別：處理字串解析 ---
class ParserUtils {
public:
    static string cleanRawText(string path) {
        ifstream fin(path.c_str());
        if (!fin) return "";
        string out, line;
        bool in_block = false;
        while (getline(fin, line)) {
            for (size_t i = 0; i < line.size(); ++i) {
                if (!in_block) {
                    // 只處理 /* */ 註解 [cite: 1, 31, 122]
                    if (i + 1 < line.size() && line[i] == '/' && line[i+1] == '*') { in_block = true; i++; continue; }
                    out += line[i];
                } else {
                    if (i + 1 < line.size() && line[i] == '*' && line[i+1] == '/') { in_block = false; i++; }
                }
            }
            out += " "; 
        }
        return out;
    }

    static vector<string> tokenize(const string& text) {
        vector<string> tokens;
        string cur, symbols = "(),;{}:\"\\."; 
        for (char c : text) {
            if (isspace(c)) {
                if (!cur.empty()) { tokens.push_back(cur); cur.clear(); }
            } else if (symbols.find(c) != string::npos) {
                if (!cur.empty()) { tokens.push_back(cur); cur.clear(); }
                tokens.push_back(string(1, c));
            } else cur += c;
        }
        if (!cur.empty()) tokens.push_back(cur);
        return tokens;
    }

    static string sanitize(string s) {
        string out;
        for(char c : s) if (c != '\"' && c != '(' && c != ')' && c != ';' && c != ':' && c != ',' && c != '{' && c != '}') out += c;
        return out;
    }

    static string getBaseName(string path) {
        size_t last_slash = path.find_last_of("/\\");
        string name = (last_slash == string::npos) ? path : path.substr(last_slash + 1);
        size_t last_dot = name.find_last_of(".");
        return (last_dot == string::npos) ? name : name.substr(0, last_dot);
    }
};

// --- 自然排序：處理 AB1, AB2, AB10 ---
struct NaturalOrder {
    bool operator()(const string& a, const string& b) const {
        size_t i = 0, j = 0;
        while (i < a.size() && j < b.size()) {
            if (isdigit(a[i]) && isdigit(b[j])) {
                string n1, n2;
                while (i < a.size() && isdigit(a[i])) n1 += a[i++];
                while (j < b.size() && isdigit(b[j])) n2 += b[j++];
                if (n1.size() != n2.size()) return n1.size() < n2.size();
                if (n1 != n2) return n1 < n2;
            } else {
                if (a[i] != b[j]) return a[i] < b[j];
                i++; j++;
            }
        }
        return a.size() < b.size();
    }
};

struct Cell {
    string name, output_pin_name;
    map<string, double> pin_caps; // 關鍵：依腳位名稱存電容 [cite: 13, 22, 50]
};

struct Gate {
    string inst_name, cell_type, output_net;
    map<string, string> pin_to_net;
    double output_load = 0.0;
};

class StaticTimingAnalyzer {
    map<string, Cell> library;
    map<string, Gate> gates;
    vector<string> primary_outputs;
    string official_lib_name, mod_base;

public:
    void parseLiberty(const string& filename) {
        string raw = ParserUtils::cleanRawText(filename);
        vector<string> tokens = ParserUtils::tokenize(raw);
        for (size_t i = 0; i < tokens.size(); ++i) {
            // 修正 1：抓取 library 內的名稱作為輸出檔名 [cite: 1, 31, 78, 122]
            if (tokens[i] == "library") {
                while (tokens[i] != "(") i++;
                official_lib_name = ParserUtils::sanitize(tokens[++i]);
            } else if (tokens[i] == "cell") {
                Cell c;
                while (tokens[i] != "(") i++;
                c.name = ParserUtils::sanitize(tokens[++i]);
                int cb = 0;
                while (++i < tokens.size()) {
                    if (tokens[i] == "{") cb++;
                    if (tokens[i] == "}") { if (--cb == 0) break; }
                    if (tokens[i] == "pin") {
                        while (tokens[i] != "(") i++;
                        string p_name = ParserUtils::sanitize(tokens[++i]);
                        int pb = 0;
                        while (++i < tokens.size()) {
                            if (tokens[i] == "{") pb++;
                            if (tokens[i] == "}") { if (--pb == 0) break; }
                            // 修正腳位資訊解析 [cite: 13, 22, 50, 81]
                            if (tokens[i] == "direction") {
                                while (tokens[i] != ":") i++;
                                if (ParserUtils::sanitize(tokens[++i]) == "output") c.output_pin_name = p_name;
                            } else if (tokens[i] == "capacitance") {
                                while (tokens[i] != ":") i++;
                                c.pin_caps[p_name] = stod(ParserUtils::sanitize(tokens[++i]));
                            }
                        }
                    }
                }
                library[c.name] = c;
            }
        }
    }

    void parseNetlist(const string& filename) {
        mod_base = ParserUtils::getBaseName(filename);
        string raw = ParserUtils::cleanRawText(filename);
        vector<string> tokens = ParserUtils::tokenize(raw);
        for (size_t i = 0; i < tokens.size(); ++i) {
            string t = tokens[i];
            if (t == "output") {
                while (++i < tokens.size() && tokens[i] != ";") {
                    string n = ParserUtils::sanitize(tokens[i]);
                    if (!n.empty()) primary_outputs.push_back(n);
                }
            } else if (library.count(t)) {
                Gate g; g.cell_type = t;
                g.inst_name = ParserUtils::sanitize(tokens[++i]);
                while (++i < tokens.size() && tokens[i] != ";") {
                    // 修正 2：穩健解析 .PIN(NET) 格式，不受空格影響
                    if (tokens[i] == ".") {
                        string p_name = ParserUtils::sanitize(tokens[++i]);
                        while (tokens[i] != "(") i++;
                        string n_name = ParserUtils::sanitize(tokens[++i]);
                        g.pin_to_net[p_name] = n_name;
                        if (p_name == library[g.cell_type].output_pin_name) g.output_net = n_name;
                    }
                }
                gates[g.inst_name] = g;
            }
        }
    }

    void step1_CalculateLoad() {
        for (auto &it : gates) {
            Gate &g = it.second;
            g.output_load = 0.0;
            // 處理 Primary Output 固定負載 (0.03 pf)
            for (const string& po : primary_outputs) {
                if (g.output_net == po) { g.output_load += 0.03; break; }
            }
            // 處理 Fanout 電容負載
            for (auto &it2 : gates) {
                Gate &fg = it2.second;
                Cell &fc = library[fg.cell_type];
                for (auto const& p_pair : fg.pin_to_net) {
                    if (p_pair.second == g.output_net && p_pair.first != fc.output_pin_name) {
                        g.output_load += fc.pin_caps[p_pair.first];
                    }
                }
            }
        }
    }

    void outputLoadFile() {
        vector<string> gnames;
        for (auto const& it : gates) gnames.push_back(it.first);
        sort(gnames.begin(), gnames.end(), NaturalOrder());

        // 修正 3：使用 Official Library Name 命名檔案
        string fileName = official_lib_name + "_" + mod_base + "_load.txt";
        ofstream fout(fileName.c_str());
        for (const string& n : gnames) {
            fout << n << " " << fixed << setprecision(6) << gates[n].output_load << endl;
        }
        fout.close();
    }
};

int main(int argc, char* argv[]) {
    if (argc < 4) return 1;
    string v_file, lib_file;
    for (int i = 1; i < argc; ++i) {
        if (string(argv[i]) == "-l") lib_file = argv[++i];
        else if (v_file.empty() && argv[i][0] != '-') v_file = argv[i];
    }
    StaticTimingAnalyzer sta;
    sta.parseLiberty(lib_file);
    sta.parseNetlist(v_file);
    sta.step1_CalculateLoad();
    sta.outputLoadFile();
    return 0;
}