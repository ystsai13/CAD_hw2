#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <sstream>
#include <iomanip>

using namespace std;

// --- 工具類別 ---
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
                    // Netlist 可能有 // 註解，Liberty 只有 /* */ 
                    if (i + 1 < line.size() && line[i] == '/' && line[i+1] == '/') break;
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
        string cur, symbols = "(),;{}:\"\\."; // 點號 '.' 獨立分開以利處理 (. ZN(n1)) 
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

    // 嚴格 sanitize：只移除語法符號，保留大小寫與數字 
    static string sanitize(string s) {
        string out;
        for(char c : s) if (c != '\"' && c != '(' && c != ')' && c != ';' && c != ':' && c != ',') out += c;
        return out;
    }

    static string getBaseName(string path) {
        size_t last_slash = path.find_last_of("/\\");
        string name = (last_slash == string::npos) ? path : path.substr(last_slash + 1);
        size_t last_dot = name.find_last_of(".");
        return (last_dot == string::npos) ? name : name.substr(0, last_dot);
    }
};

// --- 自然排序比較器 (Natural Sort) ---
// 解決 AB1, AB2, AB10 的排序問題，且不限數字長度 
struct NaturalOrder {
    bool operator()(const string& a, const string& b) const {
        size_t ia = 0, ib = 0;
        while (ia < a.size() && !isdigit(a[ia])) ia++;
        while (ib < b.size() && !isdigit(b[ib])) ib++;
        
        string pref_a = a.substr(0, ia), pref_b = b.substr(0, ib);
        if (pref_a != pref_b) return pref_a < pref_b;
        
        string num_a = a.substr(ia), num_b = b.substr(ib);
        if (num_a.size() != num_b.size()) return num_a.size() < num_b.size();
        return num_a < num_b;
    }
};

// --- 資料結構 ---
struct TimingTable {
    vector<double> index_1, index_2;
    vector<vector<double>> values;
};

struct Cell {
    string name, output_pin_name;
    map<string, double> pin_caps; // 使用名稱對應，無視順序 
    // 預留 Step 2 所需的 Table 資料
    map<string, TimingTable> tables; 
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
    string lib_base, mod_base;

public:
    void setNames(string l, string m) { lib_base = l; mod_base = m; }

    void parseLiberty(const string& filename) {
        string raw = ParserUtils::cleanRawText(filename);
        vector<string> tokens = ParserUtils::tokenize(raw);
        for (size_t i = 0; i < tokens.size(); ++i) {
            if (tokens[i] == "cell") {
                Cell c;
                while (tokens[i] != "(") i++;
                c.name = ParserUtils::sanitize(tokens[++i]);
                int cb = 0;
                while (++i < tokens.size()) {
                    if (tokens[i] == "{") cb++;
                    if (tokens[i] == "}") { if (--cb == 0) break; }
                    if (tokens[i] == "pin") {
                        while (tokens[i] != "(") i++;
                        string p_name = ParserUtils::sanitize(tokens[++i]); // 保持大小寫
                        int pb = 0;
                        while (++i < tokens.size()) {
                            if (tokens[i] == "{") pb++;
                            if (tokens[i] == "}") { if (--pb == 0) break; }
                            // 順序固定：direction -> capacitance 
                            if (tokens[i] == "direction") {
                                while (tokens[i] != ":") i++;
                                if (ParserUtils::sanitize(tokens[++i]) == "output") c.output_pin_name = p_name;
                            } else if (tokens[i] == "capacitance") {
                                while (tokens[i] != ":") i++;
                                i++; string val = "";
                                while (i < tokens.size() && tokens[i] != ";") val += tokens[i++];
                                try { c.pin_caps[p_name] = stod(val); } catch(...) {}
                            }
                        }
                    }
                }
                library[c.name] = c;
            }
        }
    }

    void parseNetlist(const string& filename) {
        string raw = ParserUtils::cleanRawText(filename);
        vector<string> tokens = ParserUtils::tokenize(raw);
        for (size_t i = 0; i < tokens.size(); ++i) {
            string t = ParserUtils::sanitize(tokens[i]);
            if (t == "output") {
                while (++i < tokens.size() && tokens[i] != ";") {
                    string n = ParserUtils::sanitize(tokens[i]);
                    if (!n.empty()) primary_outputs.push_back(n);
                }
            } else if (library.count(t)) {
                Gate g; g.cell_type = t;
                g.inst_name = ParserUtils::sanitize(tokens[++i]);
                while (++i < tokens.size() && tokens[i] != ";") {
                    if (tokens[i] == ".") { // 處理 (. ZN(n1)) 格式 
                        i++; 
                        while (i < tokens.size() && ParserUtils::sanitize(tokens[i]).empty()) i++;
                        string pin = ParserUtils::sanitize(tokens[i]);
                        while (i < tokens.size() && tokens[i] != "(") i++;
                        string net = ParserUtils::sanitize(tokens[++i]);
                        g.pin_to_net[pin] = net;
                        if (pin == library[g.cell_type].output_pin_name) g.output_net = net;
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
            for (const string& po : primary_outputs) {
                if (g.output_net == po) { g.output_load += 0.03; break; }
            }
            for (auto &it2 : gates) {
                Gate &fg = it2.second;
                for (auto const& p_pair : fg.pin_to_net) {
                    if (p_pair.second == g.output_net && p_pair.first != library[fg.cell_type].output_pin_name) {
                        g.output_load += library[fg.cell_type].pin_caps[p_pair.first];
                    }
                }
            }
        }
    }

    void outputLoadFile() {
        vector<string> gnames;
        for (auto const& it : gates) gnames.push_back(it.first);
        // 使用強化後的 NaturalOrder 進行 Step 1, 2, 4 排序 
        sort(gnames.begin(), gnames.end(), NaturalOrder());

        string fileName = lib_base + "_" + mod_base + "_load.txt";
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
    sta.setNames(ParserUtils::getBaseName(lib_file), ParserUtils::getBaseName(v_file));
    sta.parseLiberty(lib_file);
    sta.parseNetlist(v_file);
    sta.step1_CalculateLoad();
    sta.outputLoadFile();
    return 0;
}