#include <iostream>
#include <iomanip>
#include <cstring>
#include <map>
#include <set>
#include <vector>
#include <queue>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <cctype>

using namespace std;

struct NET;

struct GATE {
    string name; 
    int type;               // 0: INV, 1: NOR2, 2: NAND2
    bool ready, outValue;
    double inTrans, outLoad, propDelay, outTrans, delay;
    NET *outNet;
    vector<NET*> inNet;
    GATE *preGateLong;
    GATE(int , string);
};

struct NET {
    string name;
    bool isOut;
    GATE *outGate;
    vector<GATE*> inGate;
    NET(string n) { name = n, isOut = false, outGate = NULL; }
};

class MODULE {
private:
    std::string libNameFromLib;
    std::string moduleNameFromV;
    vector<double> outCap, inTrans;
    double **inCap, ***riseTable, ***fallTable, ***rTransTable, ***fTransTable;

    vector<GATE*> gateList;
    map<string, NET*> netList;
    vector<NET*> inNet, outNet;

    vector<string> longestPath, shortestPath;
    double maxPath, minPath;

    static bool is_space_char(char c) {
        return (c==' ' || c=='\t' || c=='\r' || c=='\n');
    }
    static string ltrim_str(string s) {
        size_t i = 0; while (i < s.size() && is_space_char(s[i])) ++i; return s.substr(i);
    }
    static string rtrim_str(string s) {
        if (s.empty()) return s; size_t i = s.size();
        while (i > 0 && is_space_char(s[i-1])) --i; return s.substr(0, i);
    }
    static string trim_str(string s) { return rtrim_str(ltrim_str(s)); }

static string strip_comments_from_file(const string& path, bool* ok) {
    ifstream fin(path.c_str());
    if (!fin) { *ok = false; return ""; }
    string out, line;
    bool in_block = false;

    while (getline(fin, line)) {
        string cleaned = "";
        size_t i = 0;

        while (i < line.size()) {
            if (!in_block) {

                if (i + 1 < line.size() && line[i] == '/' && line[i+1] == '/') {

                    break;
                }

                else if (i + 1 < line.size() && line[i] == '/' && line[i+1] == '*') {
                    in_block = true;
                    i += 2;
                    continue;
                }

                else {
                    cleaned.push_back(line[i]);
                    ++i;
                }
            } else {

                if (i + 1 < line.size() && line[i] == '*' && line[i+1] == '/') {
                    in_block = false;
                    i += 2;
                } else {
                    ++i;
                }
            }
        }

        out.append(cleaned);
        out.push_back('\n');
    }

    *ok = true;
    return out;
}


    static string collapse_spaces_keep_tokens(const string& in) {
        string out; out.reserve(in.size());
        bool in_space = false;
        for (size_t i = 0; i < in.size(); ++i) {
            char c = in[i];
            if (c == '\n' || c == '\t' || c == '\r') c = ' ';
            if (c == ' ') {
                if (!in_space) {
                    if (!out.empty() && out[out.size()-1] != ' ')
                        out.push_back(' ');
                    in_space = true;
                }
            } else {
                out.push_back(c);
                in_space = false;
            }
        }
        while (!out.empty() && out[out.size()-1] == ' ') out.erase(out.size()-1);
        size_t p = 0; while (p < out.size() && out[p] == ' ') ++p;
        if (p > 0) out = out.substr(p);
        return out;
    }
    static string fix_commas(const string& in) {
        string out; out.reserve(in.size());
        for (size_t i = 0; i < in.size(); ++i) {
            char c = in[i];
            if (c == ',') {
                if (!out.empty() && out[out.size()-1] == ' ')
                    out.erase(out.size()-1);
                out.push_back(',');
                size_t j = i + 1;
                while (j < in.size() && in[j] == ' ') ++j;
                if (j < in.size() && (in[j] == ')' || in[j] == ',' || in[j] == ';')) {
                } else {
                    out.push_back(' ');
                }
            } else out.push_back(c);
        }
        return out;
    }
    static string remove_space_after_dot(const string& in) {
        string out; out.reserve(in.size());
        for (size_t i = 0; i < in.size(); ++i) {
            if (in[i] == '.' && i + 1 < in.size() && in[i+1] == ' ') {
                out.push_back('.');
                size_t j = i + 2;
                while (j < in.size() && in[j] == ' ') ++j;
                if (j < in.size()) out.push_back(in[j]);
                i = j;
            } else out.push_back(in[i]);
        }
        return out;
    }
    static string remove_space_before_char(const string& in, char ch) {
        string out; out.reserve(in.size());
        for (size_t i = 0; i < in.size(); ++i) {
            if (in[i] == ' ' && i + 1 < in.size() && in[i+1] == ch) continue;
            out.push_back(in[i]);
        }
        return out;
    }

    static void split_statements_and_endmodule(const string& text_no_cmt,
                                               vector<string>& stmts,
                                               bool& have_endmodule) {
        stmts.clear(); have_endmodule = false;
        string t = collapse_spaces_keep_tokens(text_no_cmt);
        if (t.find("endmodule") != string::npos) have_endmodule = true;

        string cur = "";
        for (size_t i = 0; i < text_no_cmt.size(); ++i) {
            char c = text_no_cmt[i];
            cur.push_back(c);
            if (c == ';') {
                string s = trim_str(cur.substr(0, cur.size()-1));
                if (!s.empty()) stmts.push_back(s);
                cur.clear();
            }
        }
    }

    NET* get_or_make_net(const string& n) {
        map<string, NET*>::iterator it = netList.find(n);
        if (it != netList.end()) return it->second;
        NET* nn = new NET(n);
        netList[n] = nn;
        return nn;
    }

    void parse_instance_stmt(const string& stmt) {
        string s = stmt;
        s = collapse_spaces_keep_tokens(s);
        s = fix_commas(s);
        s = remove_space_after_dot(s);
        s = remove_space_before_char(s, ')');

        size_t lp = s.find('(');
        if (lp == string::npos) return;
        string head = trim_str(s.substr(0, lp));
        string body = s.substr(lp + 1);
        size_t rp = body.rfind(')');
        if (rp != string::npos) body = body.substr(0, rp);

        size_t sp = head.find(' ');
        if (sp == string::npos) return;
        string cell = head.substr(0, sp);
        string inst = trim_str(head.substr(sp + 1));

        int gType = -1;
        if (cell.find("INV") == 0) gType = 0;
        else if (cell.find("NOR") == 0) gType = 1;
        else if (cell.find("NAND") == 0) gType = 2;
        else return;

        GATE* tmpGate = new GATE(gType, inst);
        gateList.push_back(tmpGate);

        size_t i = 0;
        while (i < body.size()) {
            size_t dot = body.find('.', i);
            if (dot == string::npos) break;

            size_t pin_beg = dot + 1;
            while (pin_beg < body.size() && body[pin_beg] == ' ') ++pin_beg;

            size_t pin_end = pin_beg;
            while (pin_end < body.size() && body[pin_end] != '(' && body[pin_end] != ' ') ++pin_end;
            string pin = body.substr(pin_beg, pin_end - pin_beg);

            size_t lpb = body.find('(', pin_end);
            if (lpb == string::npos) break;
            size_t rpb = body.find(')', lpb + 1);
            if (rpb == string::npos) break;

            string net = body.substr(lpb + 1, rpb - (lpb + 1));
            net = trim_str(net);

            NET* theNet = get_or_make_net(net);

           if (!pin.empty()) {

    bool isOutput = false;
    if (pin[0] == 'Z') {
        isOutput = true;
    } else if (gType == 0 && pin[0] == 'Y') {
        isOutput = true;
    }

    if (isOutput) {
        theNet->outGate = tmpGate;
        tmpGate->outNet = theNet;
    } else {
        theNet->inGate.push_back(tmpGate);

        if (gType == 0) {
            tmpGate->inNet[0] = theNet;
        } else {
            int idx = 0;

            if (pin[0] == 'A') {
                if (pin.size() >= 2 && pin[1] == '2')
                    idx = 1;
                else
                    idx = 0;
            } else if (pin[0] == 'B') {
                idx = 1;
            } else {
                idx = 0;
                if (tmpGate->inNet.size() >= 2 && tmpGate->inNet[0] != NULL)
                    idx = 1;
            }

            if (idx < (int)tmpGate->inNet.size())
                tmpGate->inNet[idx] = theNet;
        }
    }
}


            i = rpb + 1;
            while (i < body.size() && (body[i] == ' ' || body[i] == ',')) ++i;
        }
    }

    void parse_verilog_clean(const string& vfile) {
        bool ok = false;
        string raw = strip_comments_from_file(vfile, &ok);
        if (!ok) {
            cerr << "Cannot open verilog file: " << vfile << "\n";
            exit(0);
        }

        vector<string> stmts;
        bool have_endmodule = false;
        split_statements_and_endmodule(raw, stmts, have_endmodule);

        for (size_t idx = 0; idx < stmts.size(); ++idx) {
            string s = stmts[idx];

            s = collapse_spaces_keep_tokens(s);
            s = fix_commas(s);
            s = remove_space_after_dot(s);
            s = remove_space_before_char(s, ')');

            if (s.size() >= 6 && s.substr(0,6) == "module") {
                string body = trim_str(s.substr(6));
                size_t paren = body.find('(');
                string head = (paren==string::npos) ? body : body.substr(0, paren);
                stringstream ss(head);
                string tok; ss >> tok;
                if (!tok.empty()) moduleNameFromV = tok;
                continue;
            } else if (s.size() >= 6 && s.substr(0,6) == "input ") {
                string body = trim_str(s.substr(6));
                size_t start = 0;
                while (start < body.size()) {
                    size_t comma = body.find(',', start);
                    string tok = (comma == string::npos) ? body.substr(start) : body.substr(start, comma - start);
                    tok = trim_str(tok);
                    if (!tok.empty()) {
                        NET* n = get_or_make_net(tok);
                        inNet.push_back(n);
                    }
                    if (comma == string::npos) break;
                    start = comma + 1;
                }
            } else if (s.size() >= 7 && s.substr(0,7) == "output ") {
                string body = trim_str(s.substr(7));
                size_t start = 0;
                while (start < body.size()) {
                    size_t comma = body.find(',', start);
                    string tok = (comma == string::npos) ? body.substr(start) : body.substr(start, comma - start);
                    tok = trim_str(tok);
                    if (!tok.empty()) {
                        NET* n = get_or_make_net(tok);
                        n->isOut = true;
                        outNet.push_back(n);
                    }
                    if (comma == string::npos) break;
                    start = comma + 1;
                }
            } else if (s.size() >= 5 && s.substr(0,5) == "wire ") {
                string body = trim_str(s.substr(5));
                size_t start = 0;
                while (start < body.size()) {
                    size_t comma = body.find(',', start);
                    string tok = (comma == string::npos) ? body.substr(start) : body.substr(start, comma - start);
                    tok = trim_str(tok);
                    if (!tok.empty()) (void)get_or_make_net(tok);
                    if (comma == string::npos) break;
                    start = comma + 1;
                }
            } else if (s == "endmodule") {
            } else {
                parse_instance_stmt(s);
            }
        }
    }

public:
    MODULE(char*, char*);
    void STA();
    void OutFile(string, string, const string&);
    void debugDumpLibTiming() const;
    void debugDumpLibTimingFull() const;
    static bool NameCompare(const GATE* a, const GATE* b) {
        const string& A = a->name;
        const string& B = b->name;
        size_t ia = 0; while (ia < A.size() && !isdigit((unsigned char)A[ia])) ++ia;
        size_t ib = 0; while (ib < B.size() && !isdigit((unsigned char)B[ib])) ++ib;

        string pa = A.substr(0, ia);
        string pb = B.substr(0, ib);
        if (pa != pb) return pa < pb;

        if (ia < A.size() && ib < B.size()) {
            int na = atoi(A.c_str() + ia);
            int nb = atoi(B.c_str() + ib);
            if (na != nb) return na < nb;
        }
        return A < B;
    }
    std::vector<std::vector<int>> parse_patterns(const std::string& path);
    void run_one_pattern(const std::vector<int>& piVals);

};

GATE::GATE(int gType, string gName) {
    if (gType == 0) {
        type = 0;
        inNet.resize(1);
    } else {
        type = gType;
        inNet.resize(2);
    }
    name = gName;
    ready = 0;
    outLoad = 0;
    propDelay = 0;
    inTrans = 0;
    outTrans = 0;
    delay = 0;
    preGateLong = NULL;
    outValue = 0;
}

MODULE::MODULE (char *inFile, char *libFile) {
    parse_verilog_clean(string(inFile));

    ifstream lib;
    string s, s2, tmpS, gateName, netName;
    double num;
    int i, j, k;
    size_t found, found2;
    int choose = -9;
    lib.open(libFile);

    while (getline(lib, s)) {
        if (libNameFromLib.empty()) {
            string low = s;
            for (size_t _i=0; _i<low.size(); ++_i)
                low[_i] = (char)tolower((unsigned char)low[_i]);
            if (low.find("library") != string::npos && s.find('(') != string::npos && s.find(')') != string::npos) {
                size_t lp = s.find('(');
                size_t rp = s.find(')', lp==string::npos?0:lp+1);
                if (lp != string::npos && rp != string::npos && rp > lp+1) {
                    string name = trim_str(s.substr(lp+1, rp-lp-1));
                    if (!name.empty()) libNameFromLib = name;
                }
            }
        }
        if (s.find("lu_table_template") != string::npos) {
            getline(lib, s);
            while (s.find("index") == string::npos)
                getline(lib,s);
            found = s.find("\"");
            found2 = s.rfind("\"");
            s = s.substr(found + 1, found2 - found - 1);
            found = s.find(",");
            while (found != string::npos) {
                outCap.push_back(atof(s.substr(0, found).c_str()));
                s = s.substr(found + 1);
                found = s.find(",");
            }
            outCap.push_back(atof(s.c_str()));

            getline(lib, s);
            found = s.find("\"");
            found2 = s.rfind("\"");
            s = s.substr(found + 1, found2 - found - 1);
            found = s.find(",");
            while (found != string::npos) {
                inTrans.push_back(atof(s.substr(0, found).c_str()));
                s = s.substr(found + 1);
                found = s.find(",");
            }
            inTrans.push_back(atof(s.c_str()));

            inCap = new double*[3];
            riseTable = new double**[3];
            fallTable = new double**[3];
            rTransTable = new double**[3];
            fTransTable = new double**[3];

            for (i = 0; i < 3; i++) {
                inCap[i] = new double[2];
                riseTable[i] = new double*[inTrans.size()];
                fallTable[i] = new double*[inTrans.size()];
                rTransTable[i] = new double*[inTrans.size()];
                fTransTable[i] = new double*[inTrans.size()];
                for (j = 0; j < (int)inTrans.size(); j++) {
                    riseTable[i][j] = new double[outCap.size()];
                    fallTable[i][j] = new double[outCap.size()];
                    rTransTable[i][j] = new double[outCap.size()];
                    fTransTable[i][j] = new double[outCap.size()];
                }
            }
        }
        else if (s.find("cell (") != string::npos) {
            if (s.find("INV") != string::npos) {
                k = 0;
            }
            else if (s.find("NOR") != string::npos) {
                k = 1;
            }
            else if (s.find("NAND") != string::npos) {
                k = 2;
            }
            for (i = 0; i < 3; i++)
                getline(lib, s);
            found = s.find(":");
            found2 = s.find(";");
            s = s.substr(found + 2, found2 - found - 2);
            inCap[k][0] = atof(s.c_str());
            getline(lib, s);
            if (k != 0) {
                for (i = 0; i < 3; i++)
                    getline(lib, s);
                found = s.find(":");
                found2 = s.find(";");
                s = s.substr(found + 2, found2 - found - 2);
                inCap[k][1] = atof(s.c_str());
                getline(lib, s);
            }
            while (s.find("timing") == string::npos)
                getline(lib, s);
            for (i = 0; i < 2; i++) 
                getline(lib, s);
            i = 0;
            while (i < (int)inTrans.size()) {
                found = s.find("\"");
                found2 = s.rfind("\"");
                s = s.substr(found + 1, found2 - found - 1);
                j = 0;
                found = s.find(",");
                while (found != string::npos) {
                    riseTable[k][i][j] = atof(s.substr(0, found).c_str());
                    s = s.substr(found + 1);
                    found = s.find(",");
                    j++;
                }
                riseTable[k][i][j] = atof(s.c_str());
                getline(lib, s);
                i++;
            }
            for (i = 0; i < 2; i++) {
                getline(lib, s);
                if(s.find("rise_transition")!=string::npos)
                    choose=0;
                else if(s.find("fall_transition")!=string::npos)
                    choose=1;
                else if(s.find("cell_rise")!=string::npos)
                    choose=2;
                else if(s.find("cell_fall")!=string::npos)
                    choose=3;
            }
            cout << "choose table 2, k = " << choose << ", " << k << endl;
            i = 0;
            while (i < (int)inTrans.size()) {
                found = s.find("\"");
                found2 = s.rfind("\"");
                s = s.substr(found + 1, found2 - found - 1);
                j = 0;
                found = s.find(",");
                if (choose == 0) {
                    while (found != string::npos) {
                    rTransTable[k][i][j] = atof(s.substr(0, found).c_str());
                    s = s.substr(found + 1);
                    found = s.find(",");
                    j++;
                    }
                    rTransTable[k][i][j] = atof(s.c_str());
                    getline(lib, s);
                    i++;
                } else if (choose == 1) {
                    while (found != string::npos) {
                    fTransTable[k][i][j] = atof(s.substr(0, found).c_str());
                    s = s.substr(found + 1);
                    found = s.find(",");
                    j++;
                    }
                    fTransTable[k][i][j] = atof(s.c_str());
                    getline(lib, s);
                    i++;
                } else if (choose == 2) {
                    while (found != string::npos) {
                    riseTable[k][i][j] = atof(s.substr(0, found).c_str());
                    s = s.substr(found + 1);
                    found = s.find(",");
                    j++;
                    }
                    riseTable[k][i][j] = atof(s.c_str());
                    getline(lib, s);
                    i++;
                } else if (choose == 3) {
                    while (found != string::npos) {
                    fallTable[k][i][j] = atof(s.substr(0, found).c_str());
                    s = s.substr(found + 1);
                    found = s.find(",");
                    j++;
                    }
                    fallTable[k][i][j] = atof(s.c_str());
                    getline(lib, s);
                    i++;
                }
            }
            choose = -9;
            cout << "current line after choose table 2: " << s << endl;
            for (i = 0; i < 2; i++) {
                getline(lib, s);
                cout << "in loop choose line: " << s << endl;
                if(s.find("rise_transition")!=string::npos)
                    choose=0;
                else if(s.find("fall_transition")!=string::npos)
                    choose=1;
                else if(s.find("cell_rise")!=string::npos)
                    choose=2;
                else if(s.find("cell_fall")!=string::npos)
                    choose=3;
            }
            cout << "choose table 3, k = " << choose << ", " << k << endl;
            i = 0;
            while (i < (int)inTrans.size()) {
                found = s.find("\"");
                found2 = s.rfind("\"");
                s = s.substr(found + 1, found2 - found - 1);
                j = 0;
                found = s.find(",");
                if (choose == 0) {
                    while (found != string::npos) {
                    rTransTable[k][i][j] = atof(s.substr(0, found).c_str());
                    s = s.substr(found + 1);
                    found = s.find(",");
                    j++;
                    }
                    rTransTable[k][i][j] = atof(s.c_str());
                    getline(lib, s);
                    i++;
                } else if (choose == 1) {
                    while (found != string::npos) {
                    fTransTable[k][i][j] = atof(s.substr(0, found).c_str());
                    s = s.substr(found + 1);
                    found = s.find(",");
                    j++;
                    }
                    fTransTable[k][i][j] = atof(s.c_str());
                    getline(lib, s);
                    i++;
                } else if (choose == 2) {
                    while (found != string::npos) {
                    riseTable[k][i][j] = atof(s.substr(0, found).c_str());
                    s = s.substr(found + 1);
                    found = s.find(",");
                    j++;
                    }
                    riseTable[k][i][j] = atof(s.c_str());
                    getline(lib, s);
                    i++;
                } else if (choose == 3) {
                    while (found != string::npos) {
                    fallTable[k][i][j] = atof(s.substr(0, found).c_str());
                    s = s.substr(found + 1);
                    found = s.find(",");
                    j++;
                    }
                    fallTable[k][i][j] = atof(s.c_str());
                    getline(lib, s);
                    i++;
                }
            }
            for (i = 0; i < 2; i++)
                getline(lib, s);
            i = 0;
            while (i < (int)inTrans.size()) {
                found = s.find("\"");
                found2 = s.rfind("\"");
                s = s.substr(found + 1, found2 - found - 1);
                j = 0;
                found = s.find(",");
                while (found != string::npos) {
                    fTransTable[k][i][j] = atof(s.substr(0, found).c_str());
                    s = s.substr(found + 1);
                    found = s.find(",");
                    j++;
                }
                fTransTable[k][i][j] = atof(s.c_str());
                getline(lib, s);
                i++;
            }
        }
    }

    lib.close();
{
        bool need_fix = false;
        for (int gt = 0; gt < 3; ++gt) {
            int nPins = (gt == 0 ? 1 : 2);
            for (int p = 0; p < nPins; ++p) {
                if (inCap[gt][p] <= 0.0) {
                    need_fix = true;
                    break;
                }
            }
            if (need_fix) break;
        }

        if (need_fix) {
            ifstream lib2(libFile);
            if (!lib2) {
                cerr << "Warning: cannot reopen lib file for inCap fix: "
                     << libFile << "\n";
            } else {
                string line;
                int curType = -1; // 0:INV, 1:NOR2, 2:NAND2

                while (getline(lib2, line)) {
                    if (line.find("cell (") != string::npos) {
                        if (line.find("INV") != string::npos)      curType = 0;
                        else if (line.find("NOR") != string::npos) curType = 1;
                        else if (line.find("NAND") != string::npos)curType = 2;
                        else                                       curType = -1;
                    }
                    else if (curType != -1 && line.find("pin(") != string::npos) {
                        size_t p1 = line.find("pin(");
                        size_t p2 = line.find(')', (p1 == string::npos) ? 0 : p1 + 4);
                        string pinName;
                        if (p1 != string::npos && p2 != string::npos && p2 > p1 + 4)
                            pinName = trim_str(line.substr(p1 + 4, p2 - (p1 + 4)));

                        bool   isInput = false;
                        double capVal  = 0.0;
                        bool   capFound= false;

                        string pline;
                        while (getline(lib2, pline)) {
                            if (pline.find("direction") != string::npos) {
                                if (pline.find("input") != string::npos)
                                    isInput = true;
                            }
                            if (pline.find("capacitance") != string::npos) {
                                size_t cpos = pline.find(':');
                                size_t cend = pline.find(';',
                                              (cpos == string::npos) ? 0 : cpos + 1);
                                if (cpos != string::npos &&
                                    cend != string::npos && cend > cpos + 1) {
                                    string v = trim_str(
                                        pline.substr(cpos + 1, cend - (cpos + 1)));
                                    capVal   = atof(v.c_str());
                                    capFound = true;
                                }
                            }
                            if (pline.find('}') != string::npos)
                                break;
                        }

                        if (isInput && capFound &&
                            curType >= 0 && curType < 3) {

                            int idx = 0;
                            if (curType == 0) {
                                idx = 0;
                            } else {
                                if (!pinName.empty()) {
                                    if (pinName[0] == 'A') {
                                        if (pinName.size() >= 2 &&
                                            pinName[1] == '2')
                                            idx = 1;
                                        else
                                            idx = 0;
                                    } else if (pinName[0] == 'B') {
                                        idx = 1;
                                    } else {
                                        idx = (inCap[curType][0] > 0.0) ? 1 : 0;
                                    }
                                }
                            }
                            inCap[curType][idx] = capVal;
                        }
                    }
                }
                lib2.close();
            }
        }
    }
}
/* //debug
void MODULE::debugDumpLibTimingFull() const {
    cout << "================ LIB TIMING FULL DUMP ================\n";
    cout << "Library name parsed from lib: "
         << (libNameFromLib.empty() ? "(unknown)" : libNameFromLib) << "\n\n";

    if (inTrans.empty() || outCap.empty()) {
        cout << "inTrans or outCap is empty – lib timing tables were not loaded.\n";
        cout << "======================================================\n";
        return;
    }

    cout << fixed << setprecision(6);


    cout << "index_1 (input transition) size = " << inTrans.size() << "\n  ";
    for (size_t i = 0; i < inTrans.size(); ++i) {
        cout << inTrans[i];
        if (i + 1 < inTrans.size()) cout << ", ";
    }
    cout << "\n";

    cout << "index_2 (output capacitance) size = " << outCap.size() << "\n  ";
    for (size_t i = 0; i < outCap.size(); ++i) {
        cout << outCap[i];
        if (i + 1 < outCap.size()) cout << ", ";
    }
    cout << "\n\n";


    const char* typeName[3] = {"INV", "NOR2", "NAND2"};
    cout << "Input pin capacitance per cell type (inCap[type][pin]):\n";
    for (int t = 0; t < 3; ++t) {
        int nPins = (t == 0 ? 1 : 2);
        cout << "  " << typeName[t] << ": ";
        for (int p = 0; p < nPins; ++p) {
            cout << "pin" << (p+1) << "=" << inCap[t][p];
            if (p + 1 < nPins) cout << ", ";
        }
        cout << "\n";
    }
    cout << "\n";


    auto dump_one_table = [&](const char* tblName, double*** tbl) {
        cout << "------------------------------------------------------\n";
        cout << tblName << "\n";
        for (int t = 0; t < 3; ++t) {
            cout << "\n[" << typeName[t] << "] " << tblName << "\n";


            cout << "      s\\C";
            for (size_t j = 0; j < outCap.size(); ++j) {
                cout << setw(12) << outCap[j];
            }
            cout << "\n";

            for (size_t i = 0; i < inTrans.size(); ++i) {
                cout << "  s=" << setw(6) << inTrans[i];
                for (size_t j = 0; j < outCap.size(); ++j) {
                    cout << setw(12) << tbl[t][i][j];
                }
                cout << "\n";
            }
        }
        cout << "\n";
    };

    if (riseTable && fallTable && rTransTable && fTransTable) {
        dump_one_table("riseTable : cell_rise delay",       riseTable);
        dump_one_table("fallTable : cell_fall delay",       fallTable);
        dump_one_table("rTransTable : rise_transition",     rTransTable);
        dump_one_table("fTransTable : fall_transition",     fTransTable);
    } else {
        cout << "One or more timing tables are null – cannot dump.\n";
    }

    cout << "================ END LIB TIMING FULL DUMP ============\n\n";
}
//debug */
void MODULE::STA () {
    int i, j, k;
    bool tmpReady;
    double A, B, s1, s2, c1, c2;
    GATE* tmpGate, *tmpGate2;
    NET* tmpNet;
    queue<GATE*> gateQ;
    
    for (i = 0; i < (int)inNet.size(); i++) {
        tmpNet = inNet[i];
        for (j = 0; j < (int)tmpNet->inGate.size(); j++)
            gateQ.push(tmpNet->inGate[j]);
    }

    while (!gateQ.empty()) {
        tmpGate = gateQ.front();
        gateQ.pop();
        if (!tmpGate->ready) {
            tmpReady = true;
            for (i = 0; i < (int)tmpGate->inNet.size(); i++) {
                tmpNet = tmpGate->inNet[i];
                if (!tmpNet) continue;     
                if (tmpNet->outGate) {
                    if (!tmpNet->outGate->ready)
                        tmpReady = false;
                    else if (tmpNet->outGate->delay > tmpGate->delay) {
                        tmpGate->delay = tmpNet->outGate->delay;
                        tmpGate->inTrans = tmpNet->outGate->outTrans;
                        tmpGate->preGateLong = tmpNet->outGate;
                    }
                }
            }
            if (tmpReady) {
                tmpGate->ready = true;
                tmpGate->delay += 0.005;
                tmpNet = tmpGate->outNet;
                if (!tmpNet) continue; 
                if (tmpNet->isOut)
                    tmpGate->outLoad += 0.03;
                for (i = 0; i < (int)tmpNet->inGate.size(); i++) {
                    GATE* ng = tmpNet->inGate[i];
                    for (j = 0; j < (int)ng->inNet.size(); j++) {
                        if (tmpNet->name == ng->inNet[j]->name) {
                            tmpGate->outLoad += inCap[ng->type][j];
                            break;
                        }
                    }
                    gateQ.push(ng);
                }

                if (tmpGate->inTrans < inTrans[0])
                    s1 = inTrans[0], s2 = inTrans[1], j = 0;
                else if (tmpGate->inTrans >= inTrans[inTrans.size()-1])
                    s1 = inTrans[inTrans.size()-2], s2 = inTrans[inTrans.size()-1], j = (int)inTrans.size()-2;
                else {
                    for (i = 0; i < (int)inTrans.size()-1; i++) {
                        if (inTrans[i] <= tmpGate->inTrans && tmpGate->inTrans < inTrans[i+1]) {
                            s1 = inTrans[i], s2 = inTrans[i+1];
                            j = i;
                            break;
                        }
                    }
                }
                if (tmpGate->outLoad < outCap[0])
                    c1 = outCap[0], c2 = outCap[1], k = 0;
                else if (tmpGate->outLoad >= outCap[outCap.size()-1])
                    c1 = outCap[outCap.size()-2], c2 = outCap[outCap.size()-1], k = (int)outCap.size()-2;
                else {
                    for (i = 0; i < (int)outCap.size()-1; i++) {
                        if (outCap[i] <= tmpGate->outLoad && tmpGate->outLoad < outCap[i+1]) {
                            c1 = outCap[i], c2 = outCap[i+1];
                            k = i;
                            break;
                        }
                    }
                }

                // fall delay
                A = fallTable[tmpGate->type][j][k] + (tmpGate->inTrans - s1) * (fallTable[tmpGate->type][j + 1][k] - fallTable[tmpGate->type][j][k]) / (s2 - s1);
                B = fallTable[tmpGate->type][j][k + 1] + (tmpGate->inTrans - s1) * (fallTable[tmpGate->type][j + 1][k + 1] - fallTable[tmpGate->type][j][k + 1]) / (s2 - s1);
                double d_fall = A + (tmpGate->outLoad - c1) * (B - A) / (c2 - c1);

                // rise delay
                A = riseTable[tmpGate->type][j][k] + (tmpGate->inTrans - s1) * (riseTable[tmpGate->type][j + 1][k] - riseTable[tmpGate->type][j][k]) / (s2 - s1);
                B = riseTable[tmpGate->type][j][k + 1] + (tmpGate->inTrans - s1) * (riseTable[tmpGate->type][j + 1][k + 1] - riseTable[tmpGate->type][j][k + 1]) / (s2 - s1);
                double d_rise = A + (tmpGate->outLoad - c1) * (B - A) / (c2 - c1);

                if (d_fall >= d_rise) {
                    tmpGate->propDelay = d_fall;
                    A = fTransTable[tmpGate->type][j][k] + (tmpGate->inTrans - s1) * (fTransTable[tmpGate->type][j + 1][k] - fTransTable[tmpGate->type][j][k]) / (s2 - s1);
                    B = fTransTable[tmpGate->type][j][k + 1] + (tmpGate->inTrans - s1) * (fTransTable[tmpGate->type][j + 1][k + 1] - fTransTable[tmpGate->type][j][k + 1]) / (s2 - s1);
                    tmpGate->outTrans = A + (tmpGate->outLoad - c1) * (B - A) / (c2 - c1);
                } else {
                    tmpGate->propDelay = d_rise;
                    tmpGate->outValue = 1;
                    A = rTransTable[tmpGate->type][j][k] + (tmpGate->inTrans - s1) * (rTransTable[tmpGate->type][j + 1][k] - rTransTable[tmpGate->type][j][k]) / (s2 - s1);
                    B = rTransTable[tmpGate->type][j][k + 1] + (tmpGate->inTrans - s1) * (rTransTable[tmpGate->type][j + 1][k + 1] - rTransTable[tmpGate->type][j][k + 1]) / (s2 - s1);
                    tmpGate->outTrans = A + (tmpGate->outLoad - c1) * (B - A) / (c2 - c1);
                }
                tmpGate->delay += tmpGate->propDelay;
            }
        }
    }

    maxPath = outNet[0]->outGate->delay - 0.005;
    minPath = outNet[0]->outGate->delay - 0.005;
    tmpGate  = outNet[0]->outGate;
    tmpGate2 = outNet[0]->outGate;

    for (i = 1; i < (int)outNet.size(); i++) {
        NET* nn = outNet[i];
        if (nn->outGate->delay - 0.005 > maxPath) {
            maxPath = nn->outGate->delay - 0.005;
            tmpGate = nn->outGate;
        }
        if (nn->outGate->delay - 0.005 < minPath) {
            minPath = nn->outGate->delay - 0.005;
            tmpGate2 = nn->outGate;
        }
    }

    while (1) {
        longestPath.push_back(tmpGate->outNet->name);
        if (!tmpGate->preGateLong) {
            longestPath.push_back(tmpGate->inNet[0]->name);
            break;
        }
        tmpGate = tmpGate->preGateLong;
    }
    while (1) {
        shortestPath.push_back(tmpGate2->outNet->name);
        if (!tmpGate2->preGateLong) {
            shortestPath.push_back(tmpGate2->inNet[0]->name);
            break;
        }
        tmpGate2 = tmpGate2->preGateLong;
    }
}

std::vector<std::vector<int>> MODULE::parse_patterns(const std::string& path) {
    std::vector<std::vector<int>> pats;
    if (path.empty()) return pats;
    std::ifstream fin(path.c_str());
    if (!fin) { std::cerr << "Cannot open pattern file: " << path << "\n"; return pats; }

    std::map<std::string,int> pi_index;
    for (size_t i = 0; i < inNet.size(); ++i) pi_index[inNet[i]->name] = (int)i;

    auto trim = [](std::string s)->std::string{
        auto issp=[](char c){return c==' '||c=='\t'||c=='\r'||c=='\n';};
        size_t i=0; while(i<s.size()&&issp(s[i])) ++i;
        size_t j=s.size(); while(j>i&&issp(s[j-1])) --j;
        return s.substr(i, j-i);
    };

    std::vector<std::string> header;
    std::string line;
    while (std::getline(fin, line)) {
        size_t cc = line.find("//");
        if (cc != std::string::npos) line = line.substr(0, cc);
        line = trim(line);
        if (line.empty()) continue;
        if (line == ".end" || line == ".END" || line == ".End") break;

        std::string lower = line;
        for (size_t i = 0; i < lower.size(); ++i) lower[i] = (char)std::tolower((unsigned char)lower[i]);
        if (lower.rfind("input", 0) == 0) {
            std::string body = trim(line.substr(5));
            for (size_t i = 0; i < body.size(); ++i) if (body[i] == ',') body[i] = ' ';
            header.clear();
            std::stringstream ss(body);
            std::string tok;
            while (ss >> tok) { tok = trim(tok); if (!tok.empty()) header.push_back(tok); }
            continue;
        }

        if (line.find('=') != std::string::npos) {
            std::vector<int> one(inNet.size(), 0);
            std::stringstream ss(line);
            std::string tok;
            while (ss >> tok) {
                size_t eq = tok.find('=');
                if (eq == std::string::npos) continue;
                std::string key = trim(tok.substr(0, eq));
                std::string val = trim(tok.substr(eq + 1));
                if (!val.empty() && val.back()==',') val.pop_back();
                auto it = pi_index.find(key);
                if (it != pi_index.end()) one[it->second] = (val == "1") ? 1 : 0;
            }
            pats.push_back(one);
            continue;
        }

        std::vector<int> bits; bits.reserve(inNet.size());
        for (char ch : line) if (ch=='0' || ch=='1') bits.push_back(ch-'0');
        if (bits.empty()) continue;

        std::vector<int> one(inNet.size(), 0);
        if (!header.empty() && header.size() == inNet.size()) {
            for (size_t i = 0; i < bits.size() && i < header.size(); ++i) {
                auto it = pi_index.find(header[i]);
                if (it != pi_index.end()) one[it->second] = bits[i];
            }
        } else {
            for (size_t i = 0; i < bits.size() && i < inNet.size(); ++i) one[i] = bits[i];
        }
        pats.push_back(one);
    }
    return pats;
}

void MODULE::run_one_pattern(const std::vector<int>& piVals) {
    for (auto* g : gateList) {
        g->ready = false; g->delay = 0.0; g->inTrans = 0.0; g->outTrans = 0.0;
        g->propDelay = 0.0; g->outValue = 0; g->preGateLong = NULL;
    }

    std::map<NET*, int> netVal;
    for (size_t i = 0; i < inNet.size(); ++i) netVal[inNet[i]] = (i < piVals.size() ? piVals[i] : 0);

    std::queue<GATE*> Q;
    for (auto* n : inNet) for (auto* g : n->inGate) Q.push(g);

    while (!Q.empty()) {
        GATE* g = Q.front(); Q.pop();
        if (g->ready) continue;

        bool inputs_ready = true;
        std::vector<double> inArr(g->inNet.size(), 0.0);
        std::vector<double> inTrs(g->inNet.size(), 0.0);
        std::vector<int>    inVals(g->inNet.size(), 0);

        for (size_t i = 0; i < g->inNet.size(); ++i) {
            NET* n = g->inNet[i];
            if (n->outGate) {
                if (!n->outGate->ready) { inputs_ready = false; break; }
                inArr[i] = n->outGate->delay;
                inTrs[i] = n->outGate->outTrans;
                inVals[i]= netVal[n];
            } else {
                inArr[i] = 0.0; inTrs[i] = 0.0;
                auto it = netVal.find(n);
                inVals[i] = (it==netVal.end()?0:it->second);
            }
        }
        if (!inputs_ready) { Q.push(g); continue; }

        int outLogic = 0;
        if (g->type == 0) { outLogic = 1 - inVals[0]; }                    // INV
        else if (g->type == 1) { outLogic = ( (inVals[0] | inVals[1]) ? 0 : 1 ); } // NOR2
        else { outLogic = ( (inVals[0] & inVals[1]) ? 0 : 1 ); }           // NAND2
        g->outValue = outLogic;

        std::vector<int> cand;
        if (g->type == 0) { cand.push_back(0); }
        else if (g->type == 1) { // NOR
            if (outLogic == 0) { for (int i=0;i<2;++i) if (inVals[i]==1) cand.push_back(i); }
            else { for (int i=0;i<2;++i) if (inVals[i]==0) cand.push_back(i); }
            if (cand.empty()) { cand.push_back(0); cand.push_back(1); }
        } else { // NAND
            if (outLogic == 1) { for (int i=0;i<2;++i) if (inVals[i]==0) cand.push_back(i); }
            else { for (int i=0;i<2;++i) if (inVals[i]==1) cand.push_back(i); }
            if (cand.empty()) { cand.push_back(0); cand.push_back(1); }
        }

        auto pick_s = [&](double tin, int& j, double& s1, double& s2){
            if (tin <= inTrans[0]) { s1=inTrans[0]; s2=inTrans[1]; j=0; return; }
            if (tin >= inTrans[inTrans.size()-1]) { j=(int)inTrans.size()-2; s1=inTrans[j]; s2=inTrans[j+1]; return; }
            for (int ii=0; ii<(int)inTrans.size()-1; ++ii) if (inTrans[ii] <= tin && tin < inTrans[ii+1]) { j=ii; s1=inTrans[ii]; s2=inTrans[ii+1]; return; }
        };
        auto pick_c = [&](double load, int& k, double& c1, double& c2){
            if (load <= outCap[0]) { c1=outCap[0]; c2=outCap[1]; k=0; return; }
            if (load >= outCap[outCap.size()-1]) { k=(int)outCap.size()-2; c1=outCap[k]; c2=outCap[k+1]; return; }
            for (int ii=0; ii<(int)outCap.size()-1; ++ii) if (outCap[ii] <= load && load < outCap[ii+1]) { k=ii; c1=outCap[ii]; c2=outCap[ii+1]; return; }
        };
        auto bilinear = [&](double*** table, int typeIdx, int sIdx, int cIdx, double s1,double s2,double c1,double c2,double inS,double outC)->double{
            double A = table[typeIdx][sIdx][cIdx] + (inS - s1) * (table[typeIdx][sIdx + 1][cIdx] - table[typeIdx][sIdx][cIdx]) / (s2 - s1);
            double B = table[typeIdx][sIdx][cIdx + 1] + (inS - s1) * (table[typeIdx][sIdx + 1][cIdx + 1] - table[typeIdx][sIdx][cIdx + 1]) / (s2 - s1);
            return A + (outC - c1) * (B - A) / (c2 - c1);
        };

        int best_i = cand[0];
        double best_prop = 0.0, best_outTr = 0.0, best_arr = 0.0, best_inTr = 0.0;
        bool first = true;
        for (int iidx : cand) {
            double tin  = inTrs[iidx];
            double arr  = inArr[iidx];
            int j=0,k=0; double s1=0,s2=0,c1=0,c2=0;
            pick_s(tin, j, s1, s2);
            pick_c(g->outLoad, k, c1, c2);
            double prop = (outLogic==1)?
                bilinear(riseTable, g->type, j, k, s1, s2, c1, c2, tin, g->outLoad) :
                bilinear(fallTable, g->type, j, k, s1, s2, c1, c2, tin, g->outLoad);
            double oTr  = (outLogic==1)?
                bilinear(rTransTable, g->type, j, k, s1, s2, c1, c2, tin, g->outLoad) :
                bilinear(fTransTable, g->type, j, k, s1, s2, c1, c2, tin, g->outLoad);
            double out_arr = arr + 0.005 + prop;

            auto better = [&](double a, double b)->bool{
                if (g->type == 2) { // NAND
                    return (outLogic==1) ? (a < b) : (a > b);
                } else if (g->type == 1) { // NOR
                    return (outLogic==0) ? (a < b) : (a > b);
                } else {
                    return a < b; // INV
                }
            };

            if (first) {
                first = false; best_i = iidx; best_prop = prop; best_outTr = oTr; best_arr = out_arr; best_inTr = tin;
            } else if (better(arr, best_arr - best_prop - 0.005)) {
                best_i = iidx; best_prop = prop; best_outTr = oTr; best_arr = out_arr; best_inTr = tin;
            }
        }

        g->inTrans  = best_inTr;
        g->propDelay= best_prop;
        g->outTrans = best_outTr;
        g->delay    = best_arr;
        g->ready    = true;

        netVal[g->outNet] = outLogic;
        for (auto* ng : g->outNet->inGate) Q.push(ng);
    }
}


static bool GateNameCompare(const GATE* a, const GATE* b) {
    const string& A = a->name;
    const string& B = b->name;
    size_t ia = 0; while (ia < A.size() && !isdigit((unsigned char)A[ia])) ++ia;
    size_t ib = 0; while (ib < B.size() && !isdigit((unsigned char)B[ib])) ++ib;

    string pa = A.substr(0, ia);
    string pb = B.substr(0, ib);
    if (pa != pb) return pa < pb;

    if (ia < A.size() && ib < B.size()) {
        int na = atoi(A.c_str() + ia);
        int nb = atoi(B.c_str() + ib);
        if (na != nb) return na < nb;
    }
    return A < B;
}


void MODULE::OutFile(string caseName, string libName, const string& patPath) {
    std::string outLib = libNameFromLib.empty() ? libName : libNameFromLib;
    std::string outMod = moduleNameFromV.empty() ? caseName : moduleNameFromV;
    
    {
        ofstream out;
        string outName;

        outName = outLib + "_" + outMod + "_load.txt";
        out.open(outName.c_str());
        sort(gateList.begin(), gateList.end(), GateNameCompare);
        for (size_t i = 0; i < gateList.size(); i++)
            out << fixed << setprecision(6) << gateList[i]->name << " " << gateList[i]->outLoad << endl;
        out.close();

        outName = outLib + "_" + outMod + "_delay.txt";
        out.open(outName.c_str());
        sort(gateList.begin(), gateList.end(), GateNameCompare);
        for (size_t i = 0; i < gateList.size(); i++)
            out << fixed << setprecision(6) << gateList[i]->name << " " << gateList[i]->outValue << " " << gateList[i]->propDelay << " " << gateList[i]->outTrans << endl;
        out.close();

        outName = outLib + "_" + outMod + "_path.txt";
        out.open(outName.c_str());
        out  << fixed << setprecision(6) << "Longest delay = " << maxPath << ", the path is: ";
        for (int i = (int)longestPath.size() - 1; i >= 0; i--) {
            if (i == 0) out << longestPath[i] << endl;
            else out << longestPath[i] << " -> ";
        }
        out << fixed << setprecision(6) << "Shortest delay = " << minPath << ", the path is: ";
        for (int i = (int)shortestPath.size() - 1; i >= 0; i--) {
            if (i == 0) out << shortestPath[i] << endl;
            else out << shortestPath[i] << " -> ";
        }
        out.close();
    }

    vector<vector<int>> patterns = parse_patterns(patPath);
    string giName = outLib + string("_") + outMod + string("_gate_info.txt");
    ofstream gout(giName.c_str());

    for (size_t p = 0; p < patterns.size(); ++p) {
        run_one_pattern(patterns[p]);
        sort(gateList.begin(), gateList.end(), GateNameCompare);
        for (auto* g : gateList) {
            gout << fixed << setprecision(6)
                 << g->name << " " << (int)g->outValue << " "
                 << g->propDelay << " " << g->outTrans << "\n";
        }
        if (p + 1 < patterns.size()) gout << "\n";
    }
    gout << endl;
    gout.close();
}

int main(int argc, char*argv[]) {
    char *inFile = nullptr, *libFile = nullptr, *patFile = nullptr;
    if (argc < 6) {
        cout << "Usage: ./sta <netlist.v> -l <lib.lib> -i <patterns.txt>" << endl;
        return 0;
    }
    for (int i = 1; i < argc; ++i) {
        string a = argv[i];
        if (a == "-l" && i + 1 < argc) libFile = argv[++i];
        else if (a == "-i" && i + 1 < argc) patFile = argv[++i];
        else if (a.size() && a[0] != '-') inFile = argv[i];
    }
    if (!inFile || !libFile || !patFile) {
        cout << "Usage: ./sta <netlist.v> -l <lib.lib> -i <patterns.txt>" << endl;
        return 0;
    }

    MODULE mod(inFile, libFile);


    //mod.debugDumpLibTiming();
    //mod.debugDumpLibTimingFull();   
    mod.STA();

    string caseName, libName;
    {
        string s = string(inFile);
        size_t found = s.rfind("/");
        size_t found2 = s.rfind(".");
        if (found != string::npos) caseName = s.substr(found + 1, found2 - found - 1);
        else caseName = s.substr(0, found2);

        string s2 = string(libFile);
        found = s2.rfind("/");
        found2 = s2.rfind(".");
        if (found != string::npos) libName = s2.substr(found + 1, found2 - found - 1);
        else libName = s2.substr(0, found2);
    }

    mod.OutFile(caseName, libName, string(patFile));
    return 0;
}
