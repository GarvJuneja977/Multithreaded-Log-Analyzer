#include "CustomLogAnalyzer.h"
#include <iostream>
#include <chrono>
#include <Windows.h>
#include <iomanip>
#include <filesystem>
#include <fstream>
#include <string>
#include <algorithm>
#include <cctype>
#include <conio.h>
#include <set>
#include <ctime>
#include <sstream>
#include <map>

using namespace std;

struct Filters {
    bool info = false;
    bool warn = false;
    bool err = false;
    bool crit = false;
    bool contentOn = false;
    string content;
};

struct State {
    bool live;
    bool stop;
    Filters flt;
    bool applyFilters;
    set<string> seen;
    CustomMutex mtx;
    CustomConditionVariable cv;
    queue<string> pending;
};

void color(const string& lvl) {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    if (lvl.find("ERROR") != string::npos) {
        SetConsoleTextAttribute(h, FOREGROUND_RED | FOREGROUND_INTENSITY);
    } else if (lvl.find("WARNING") != string::npos) {
        SetConsoleTextAttribute(h, FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    } else if (lvl.find("CRITICAL") != string::npos) {
        SetConsoleTextAttribute(h, FOREGROUND_RED | FOREGROUND_BLUE | FOREGROUND_INTENSITY);
    } else {
        SetConsoleTextAttribute(h, FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
    }
}

void resetColor() {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    SetConsoleTextAttribute(h, FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
}

string upper(string s) {
    transform(s.begin(), s.end(), s.begin(), ::toupper);
    return s;
}

string getLevel(const string& s) {
    if (s.find("INFO") != string::npos) return "INFO";
    if (s.find("WARNING") != string::npos) return "WARNING";
    if (s.find("ERROR") != string::npos) return "ERROR";
    if (s.find("CRITICAL") != string::npos) return "CRITICAL";
    return "";
}

void watcher(const string& file, State& st) {
    streampos pos = 0;
    while (st.live) {
        if (st.stop) {
            Sleep(100);
            continue;
        }

        ifstream in(file);
        if (!in.is_open()) {
            cerr << "\rWaiting for log file..." << flush;
            Sleep(500);
            continue;
        }

        in.seekg(0, ios::end);
        streampos size = in.tellg();

        if (size > pos) {
            in.seekg(pos);
            string line;
            while (getline(in, line)) {
                {
                    CustomLockGuard lk(st.mtx);
                    st.pending.push(line);
                }
                st.cv.notify_one();
            }
            pos = size;
        }
        in.close();
        Sleep(100);
    }
}

void worker(State& st) {
    map<string, ofstream> out;
    map<string, string> files = {
        {"INFO", "filtered_INFO.log"},
        {"WARNING", "filtered_WARNING.log"},
        {"ERROR", "filtered_ERROR.log"},
        {"CRITICAL", "filtered_CRITICAL.log"}
    };

    while (st.live) {
        if (st.stop) {
            Sleep(100);
            continue;
        }

        st.mtx.lock();
        st.cv.wait(st.mtx, [&st]() { return !st.pending.empty() || !st.live; });

        while (!st.pending.empty()) {
            string line = st.pending.front();
            st.pending.pop();
            st.mtx.unlock();

            if (st.seen.find(line) == st.seen.end()) {
                string lvl = getLevel(line);
                bool show = false;

                if (!st.applyFilters) {
                    show = true;
                }
                else if ((lvl == "INFO" && st.flt.info) ||
                         (lvl == "WARNING" && st.flt.warn) ||
                         (lvl == "ERROR" && st.flt.err) ||
                         (lvl == "CRITICAL" && st.flt.crit)) {
                    if (!st.flt.contentOn || (st.flt.contentOn && line.find(st.flt.content) != string::npos)) {
                        show = true;
                    }
                }

                if (show) {
                    color(line);
                    cout << line << endl;
                    resetColor();

                    if (st.applyFilters && !out[lvl].is_open()) {
                        out[lvl].open(files[lvl], ios::out | ios::app);
                    }
                    if (st.applyFilters && out[lvl].is_open()) {
                        out[lvl] << line << endl;
                        out[lvl].flush();
                    }
                }

                st.mtx.lock();
                st.seen.insert(line);
            } else {
                st.mtx.lock();
            }
        }
        st.mtx.unlock();
    }

    for (auto& [lvl, f] : out) {
        if (f.is_open()) {
            f.close();
            if (st.applyFilters) {
                cout << "Saved " << lvl << " logs to: " << files[lvl] << endl;
            }
        }
    }
}

void input(State& st, const string& file) {
    while (st.live) {
        if (_kbhit()) {
            char ch = toupper(_getch());
            bool changed = false;

            switch (ch) {
                case 'I':
                    st.flt.info = !st.flt.info;
                    st.applyFilters = true;
                    cout << "\nINFO " << (st.flt.info ? "ON" : "OFF") << endl;
                    changed = true;
                    break;
                case 'W':
                    st.flt.warn = !st.flt.warn;
                    st.applyFilters = true;
                    cout << "\nWARNING " << (st.flt.warn ? "ON" : "OFF") << endl;
                    changed = true;
                    break;
                case 'E':
                    st.flt.err = !st.flt.err;
                    st.applyFilters = true;
                    cout << "\nERROR " << (st.flt.err ? "ON" : "OFF") << endl;
                    changed = true;
                    break;
                case 'C':
                    st.flt.crit = !st.flt.crit;
                    st.applyFilters = true;
                    cout << "\nCRITICAL " << (st.flt.crit ? "ON" : "OFF") << endl;
                    changed = true;
                    break;
                case 'X':
                    st.flt = Filters();
                    st.applyFilters = false;
                    cout << "\nAll filters cleared." << endl;
                    changed = true;
                    break;
                case 'F':
                    cout << "\nEnter content filter (empty = disable): ";
                    getline(cin, st.flt.content);
                    st.flt.contentOn = !st.flt.content.empty();
                    if (st.flt.contentOn) {
                        st.applyFilters = true;
                        cout << "Content filter: " << st.flt.content << endl;
                    } else {
                        cout << "Content filter OFF" << endl;
                    }
                    changed = true;
                    break;
                case '/':
                    {
                        st.stop = true;
                        cout << "\nPaused. Search term: ";
                        string find;
                        getline(cin, find);
                        if (!find.empty()) {
                            cout << "\nSearching for: " << find << endl;
                            cout << "--------------------------------" << endl;

                            ifstream in(file);
                            string l;
                            int matches = 0;

                            while (getline(in, l)) {
                                if (l.find(find) != string::npos) {
                                    string lvl = getLevel(l);
                                    color(l);
                                    cout << l << endl;
                                    resetColor();
                                    matches++;
                                }
                            }
                            in.close();
                            cout << "--------------------------------" << endl;
                            cout << "Found " << matches << " matches" << endl;
                        }
                        st.stop = false;
                        cout << "Resumed." << endl;
                    }
                    changed = true;
                    break;
                case 'S':
                    cout << "\nCurrent Filters:" << endl;
                    if (!st.applyFilters) {
                        cout << "All logs" << endl;
                    } else {
                        cout << "INFO: " << (st.flt.info ? "ON" : "OFF") << endl;
                        cout << "WARNING: " << (st.flt.warn ? "ON" : "OFF") << endl;
                        cout << "ERROR: " << (st.flt.err ? "ON" : "OFF") << endl;
                        cout << "CRITICAL: " << (st.flt.crit ? "ON" : "OFF") << endl;
                        if (st.flt.contentOn) cout << "Content filter: " << st.flt.content << endl;
                    }
                    break;
                case 'Q':
                    cout << "\nQuitting..." << endl;
                    st.live = false;
                    return;
            }
            if (changed) {
                cout << "--------------------------------" << endl;
            }
        }
        Sleep(100);
    }
}

void start(const string& file) {
    cout << "\nLog Monitor Started - " << file << endl;
    cout << "Keys:" << endl;
    cout << "I: Toggle INFO" << endl;
    cout << "W: Toggle WARNING" << endl;
    cout << "E: Toggle ERROR" << endl;
    cout << "C: Toggle CRITICAL" << endl;
    cout << "F: Set content filter" << endl;
    cout << "X: Clear filters" << endl;
    cout << "S: Show filters" << endl;
    cout << "/: Search logs" << endl;
    cout << "Q: Quit" << endl;
    cout << "--------------------------------" << endl;

    State st;
    st.live = true;
    st.stop = false;
    st.applyFilters = false;

    CustomThread watch(bind(watcher, ref(file), ref(st)));
    CustomThread work(bind(worker, ref(st)));

    input(st, file);

    if (watch.joinable()) watch.join();
    if (work.joinable()) work.join();
}

int main() {
    const string file = "example.log";
    cout << "Simple Log Viewer" << endl;
    start(file);
    return 0;
}
