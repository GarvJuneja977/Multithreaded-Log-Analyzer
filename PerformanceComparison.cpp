#include <iostream>
#include <fstream>
#include <string>
#include <chrono>
#include <thread>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <Windows.h>
#include <vector>
#include <atomic>
#include <regex>
#include <map>
#include <sstream>
#include <iomanip>
#include <algorithm>

using namespace std;
using namespace std::chrono;

struct LogAnalysisResult {
    int infoCount = 0;
    int warningCount = 0;
    int errorCount = 0;
    int criticalCount = 0;
    map<string, int> ipAddresses;
    map<string, int> errorMessages;
    map<string, int> userActions;
    vector<string> securityViolations;
};

struct PerformanceMetrics {
    double processingTime;
    size_t linesProcessed;
    double throughput;
    LogAnalysisResult results;
};

void analyzeLine(const string& line, LogAnalysisResult& result) {
    if (line.find("INFO") != string::npos) result.infoCount++;
    else if (line.find("WARNING") != string::npos) result.warningCount++;
    else if (line.find("ERROR") != string::npos) result.errorCount++;
    else if (line.find("CRITICAL") != string::npos) result.criticalCount++;

    regex ipPattern(R"(\b(?:\d{1,3}\.){3}\d{1,3}\b)");
    auto ipBegin = sregex_iterator(line.begin(), line.end(), ipPattern);
    auto ipEnd = sregex_iterator();
    for (auto i = ipBegin; i != ipEnd; ++i) {
        result.ipAddresses[i->str()]++;
    }

    if (line.find("ERROR") != string::npos || line.find("CRITICAL") != string::npos) {
        size_t msgStart = line.find(": ") + 2;
        if (msgStart != string::npos) {
            string errorMsg = line.substr(msgStart);
            result.errorMessages[errorMsg]++;
        }
    }

    if (line.find("User") != string::npos) {
        result.userActions[line]++;
    }

    vector<string> securityKeywords = {"unauthorized", "permission denied", "failed login", "security breach"};
    for (const auto& keyword : securityKeywords) {
        if (line.find(keyword) != string::npos) {
            result.securityViolations.push_back(line);
            break;
        }
    }
}

void generateSampleLogFile(const string& filename, int numLines) {
    ofstream file(filename);

    vector<string> templates = {
        "[%s] INFO: User %s logged in from IP %s",
        "[%s] WARNING: High memory usage detected on server %s",
        "[%s] ERROR: Failed login attempt from IP %s for user %s",
        "[%s] CRITICAL: Security breach detected from IP %s",
        "[%s] INFO: Database backup completed for server %s",
        "[%s] ERROR: Permission denied for user %s accessing resource %s"
    };
    
    vector<string> users = {"john", "alice", "bob", "admin", "system"};
    vector<string> servers = {"srv01", "srv02", "srv03", "db01", "web01"};
    vector<string> ips = {"192.168.1.100", "10.0.0.50", "172.16.0.25", "192.168.0.10"};

    for (int i = 0; i < numLines; i++) {
        time_t now = time(0) + i;
        char timestamp[26];
        ctime_s(timestamp, sizeof(timestamp), &now);
        timestamp[24] = '\0';

        int templateIdx = i % templates.size();
        string user = users[i % users.size()];
        string server = servers[i % servers.size()];
        string ip = ips[i % ips.size()];

        char logLine[512];
        switch (templateIdx) {
            case 0:
                sprintf_s(logLine, templates[0].c_str(), timestamp, user.c_str(), ip.c_str());
                break;
            case 1:
                sprintf_s(logLine, templates[1].c_str(), timestamp, server.c_str());
                break;
            case 2:
                sprintf_s(logLine, templates[2].c_str(), timestamp, ip.c_str(), user.c_str());
                break;
            case 3:
                sprintf_s(logLine, templates[3].c_str(), timestamp, ip.c_str());
                break;
            case 4:
                sprintf_s(logLine, templates[4].c_str(), timestamp, server.c_str());
                break;
            case 5:
                sprintf_s(logLine, templates[5].c_str(), timestamp, user.c_str(), server.c_str());
                break;
        }
        file << logLine << endl;
    }

    file.close();
}

PerformanceMetrics analyzeSingleThreaded(const string& filename) {
    auto startTime = high_resolution_clock::now();
    size_t lineCount = 0;
    string line;
    ifstream file(filename);
    LogAnalysisResult result;

    while (getline(file, line)) {
        analyzeLine(line, result);
        lineCount++;
    }

    auto endTime = high_resolution_clock::now();
    duration<double> duration = endTime - startTime;

    PerformanceMetrics metrics;
    metrics.processingTime = duration.count();
    metrics.linesProcessed = lineCount;
    metrics.throughput = lineCount / duration.count();
    metrics.results = result;

    return metrics;
}

PerformanceMetrics analyzeMultiThreaded(const string& filename, int numThreads) {
    auto startTime = high_resolution_clock::now();
    atomic<size_t> lineCount{0};
    queue<string> logQueue;
    mutex mtx;
    condition_variable cv;
    bool finished = false;
    vector<LogAnalysisResult> threadResults(numThreads);

    auto reader = [&]() {
        ifstream file(filename);
        string line;
        while (getline(file, line)) {
            {
                lock_guard<mutex> lock(mtx);
                logQueue.push(line);
            }
            cv.notify_one();
        }
        {
            lock_guard<mutex> lock(mtx);
            finished = true;
        }
        cv.notify_all();
    };

    auto processor = [&](int threadId) {
        while (true) {
            string line;
            {
                unique_lock<mutex> lock(mtx);
                cv.wait(lock, [&]() { return !logQueue.empty() || finished; });
                if (logQueue.empty() && finished) break;
                if (!logQueue.empty()) {
                    line = logQueue.front();
                    logQueue.pop();
                }
            }
            if (!line.empty()) {
                analyzeLine(line, threadResults[threadId]);
                lineCount++;
            }
        }
    };

    thread readerThread(reader);
    vector<thread> processorThreads;
    for (int i = 0; i < numThreads; i++) {
        processorThreads.emplace_back(processor, i);
    }

    readerThread.join();
    for (auto& t : processorThreads) {
        t.join();
    }

    LogAnalysisResult finalResult;
    for (const auto& threadResult : threadResults) {
        finalResult.infoCount += threadResult.infoCount;
        finalResult.warningCount += threadResult.warningCount;
        finalResult.errorCount += threadResult.errorCount;
        finalResult.criticalCount += threadResult.criticalCount;
        
        for (const auto& [ip, count] : threadResult.ipAddresses) {
            finalResult.ipAddresses[ip] += count;
        }
        for (const auto& [msg, count] : threadResult.errorMessages) {
            finalResult.errorMessages[msg] += count;
        }
        for (const auto& [action, count] : threadResult.userActions) {
            finalResult.userActions[action] += count;
        }
        finalResult.securityViolations.insert(
            finalResult.securityViolations.end(),
            threadResult.securityViolations.begin(),
            threadResult.securityViolations.end()
        );
    }

    auto endTime = high_resolution_clock::now();
    duration<double> duration = endTime - startTime;

    PerformanceMetrics metrics;
    metrics.processingTime = duration.count();
    metrics.linesProcessed = lineCount;
    metrics.throughput = lineCount / duration.count();
    metrics.results = finalResult;

    return metrics;
}

void printAnalysisResults(const LogAnalysisResult& results) {
    cout << "\nLog Analysis Results:" << endl;
    cout << "Info Count: " << results.infoCount << endl;
    cout << "Warning Count: " << results.warningCount << endl;
    cout << "Error Count: " << results.errorCount << endl;
    cout << "Critical Count: " << results.criticalCount << endl;

    cout << "\nTop IP Addresses:" << endl;
    for (const auto& [ip, count] : results.ipAddresses) {
        cout << ip << ": " << count << " occurrences" << endl;
    }

    cout << "\nSecurity Violations Found: " << results.securityViolations.size() << endl;
}

void printMetrics(const string& mode, const PerformanceMetrics& metrics) {
    cout << "\n=== " << mode << " Performance Metrics ===" << endl;
    cout << "Processing Time: " << metrics.processingTime << " seconds" << endl;
    cout << "Lines Processed: " << metrics.linesProcessed << endl;
    cout << "Throughput: " << metrics.throughput << " lines/second" << endl;
    printAnalysisResults(metrics.results);
}


void drawASCIIGraph(const vector<double>& values, const string& title, const string& yLabel, int width = 50) {
    if (values.empty()) return;

    double maxVal = *max_element(values.begin(), values.end());
    double scale = width / maxVal;

    cout << "\n" << title << "\n";
    cout << string(yLabel.length() + width + 13, '-') << "\n";

    for (size_t i = 0; i < values.size(); i++) {
        int barLength = static_cast<int>(values[i] * scale);
        cout << setw(2) << i + 1 << " threads |";
        cout << string(barLength, '#');
        cout << " " << fixed << setprecision(2) << values[i] << "\n";
    }

    cout << string(yLabel.length() + width + 13, '-') << "\n\n";
}

void analyzeThreadScaling(const string& filename) {
    const int maxThreads = thread::hardware_concurrency();
    vector<double> throughputs, processingTimes;

    cout << "\nAnalyzing performance scaling from 1 to " << maxThreads << " threads...\n";

    for (int numThreads = 1; numThreads <= maxThreads; ++numThreads) {
        cout << "Testing with " << numThreads << " thread(s)...\n";
        auto metrics = analyzeMultiThreaded(filename, numThreads);
        throughputs.push_back(metrics.throughput);
        processingTimes.push_back(metrics.processingTime);
    }

    drawASCIIGraph(throughputs, "Throughput vs Number of Threads", "Throughput (lines/sec)");
    drawASCIIGraph(processingTimes, "Processing Time vs Number of Threads", "Time (seconds)");

    auto maxThroughputIt = max_element(throughputs.begin(), throughputs.end());
    int optimalThreads = distance(throughputs.begin(), maxThroughputIt) + 1;

    cout << "Thread Scaling Analysis Results:\n";
    cout << "Optimal number of threads: " << optimalThreads << "\n";
    cout << "Maximum throughput: " << *maxThroughputIt << " lines/second\n";
    cout << "Speedup from single thread: " << *maxThroughputIt / throughputs[0] << "x\n";
}

int main() {
    const string filename = "performance_test.log";
    const int numLines = 100000;

    cout << "Number of CPU cores available: " << thread::hardware_concurrency() << endl;
    cout << "Generating sample log file with " << numLines << " lines..." << endl;
    generateSampleLogFile(filename, numLines);

    cout << "\nRunning performance comparison...\n";

    cout << "\nRunning single-threaded analysis...\n";
    auto singleThreadedMetrics = analyzeSingleThreaded(filename);
    printMetrics("Single-threaded", singleThreadedMetrics);

    cout << "\nRunning multi-threaded analysis...\n";
    auto multiThreadedMetrics = analyzeMultiThreaded(filename, thread::hardware_concurrency() - 1);
    printMetrics("Multi-threaded", multiThreadedMetrics);

    double speedup = singleThreadedMetrics.processingTime / multiThreadedMetrics.processingTime;
    double throughputImprovement = (multiThreadedMetrics.throughput - singleThreadedMetrics.throughput)
                                 / singleThreadedMetrics.throughput * 100;

    cout << "\n=== Performance Comparison ===\n";
    cout << "Speedup factor: " << speedup << "x\n";
    cout << "Throughput improvement: " << throughputImprovement << "%\n";

    cout << "\n=== Detailed Thread Scaling Analysis ===\n";
    analyzeThreadScaling(filename);

    remove(filename.c_str());

    return 0;
}