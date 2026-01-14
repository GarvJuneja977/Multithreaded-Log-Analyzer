#ifndef CUSTOM_LOG_ANALYZER_H
#define CUSTOM_LOG_ANALYZER_H

#include <string>
#include <vector>
#include <queue>
#include <memory>
#include <functional>
#include <stdexcept>
#include <thread>
#include <Windows.h>

// Forward Declarations
class CustomConditionVariable;

// Custom Mutex Implementation
class CustomMutex {
private:
    CRITICAL_SECTION criticalSection;
    friend class CustomConditionVariable;

public:
    CustomMutex() {
        if (!InitializeCriticalSectionAndSpinCount(&criticalSection, 0x00000400)) {
            throw std::runtime_error("Failed to initialize critical section");
        }
    }

    ~CustomMutex() {
        DeleteCriticalSection(&criticalSection);
    }

    void lock() {
        EnterCriticalSection(&criticalSection);
    }

    void unlock() {
        LeaveCriticalSection(&criticalSection);
    }

    bool try_lock() {
        return TryEnterCriticalSection(&criticalSection) != 0;
    }
};

// Custom Lock Guard Implementation
class CustomLockGuard {
private:
    CustomMutex& mutex;
    bool locked;

public:
    explicit CustomLockGuard(CustomMutex& m) 
        : mutex(m), locked(true) {
        mutex.lock();
    }

    ~CustomLockGuard() {
        if (locked) {
            mutex.unlock();
        }
    }

    void unlock() {
        if (locked) {
            mutex.unlock();
            locked = false;
        }
    }
};

// Custom Condition Variable Implementation
class CustomConditionVariable {
private:
    CONDITION_VARIABLE cv;

public:
    CustomConditionVariable() {
        InitializeConditionVariable(&cv);
    }

    void notify_one() {
        WakeConditionVariable(&cv);
    }

    void notify_all() {
        WakeAllConditionVariable(&cv);
    }

    void wait(CustomMutex& mutex) {
        SleepConditionVariableCS(&cv, &mutex.criticalSection, INFINITE);
    }

    template<typename Predicate>
    void wait(CustomMutex& mutex, Predicate pred) {
        while (!pred()) {
            wait(mutex);
        }
    }
};

// Custom Thread Implementation
class CustomThread {
private:
    HANDLE threadHandle;
    std::unique_ptr<std::function<void()>> threadFunc;
    bool joined;

    static DWORD WINAPI ThreadProc(LPVOID lpParam) {
        auto* thread = static_cast<CustomThread*>(lpParam);
        if (thread->threadFunc && *thread->threadFunc) {
            (*thread->threadFunc)();
        }
        return 0;
    }

public:
    CustomThread() 
        : threadHandle(nullptr), threadFunc(nullptr), joined(true) {}

    template<typename Function>
    explicit CustomThread(Function&& func)
        : threadFunc(std::make_unique<std::function<void()>>(std::forward<Function>(func))), joined(false) 
    {
        threadHandle = CreateThread(nullptr, 0, ThreadProc, this, 0, nullptr);
        if (!threadHandle) {
            throw std::runtime_error("Failed to create thread");
        }
    }

    CustomThread(CustomThread&& other) noexcept
        : threadHandle(other.threadHandle)
        , threadFunc(std::move(other.threadFunc))
        , joined(other.joined) 
    {
        other.threadHandle = nullptr;
        other.joined = true;
    }

    ~CustomThread() {
        if (threadHandle && !joined) {
            CloseHandle(threadHandle);
        }
    }

    void join() {
        if (!joined && threadHandle) {
            WaitForSingleObject(threadHandle, INFINITE);
            CloseHandle(threadHandle);
            threadHandle = nullptr;
            joined = true;
        }
    }

    void detach() {
        if (!joined && threadHandle) {
            CloseHandle(threadHandle);
            threadHandle = nullptr;
            joined = true;
        }
    }

    bool joinable() const {
        return !joined && threadHandle != nullptr;
    }

    CustomThread& operator=(CustomThread&& other) noexcept {
        if (this != &other) {
            if (threadHandle && !joined) {
                CloseHandle(threadHandle);
            }
            threadHandle = other.threadHandle;
            threadFunc = std::move(other.threadFunc);
            joined = other.joined;

            other.threadHandle = nullptr;
            other.joined = true;
        }
        return *this;
    }

    CustomThread(const CustomThread&) = delete;
    CustomThread& operator=(const CustomThread&) = delete;
};

// Custom Log Analyzer
class CustomLogAnalyzer {
private:
    static constexpr int NUM_WORKER_THREADS = 4;

    std::string logFilePath;
    bool running;
    std::streampos lastPosition;

    std::vector<CustomThread> workerThreads;
    CustomThread monitorThread;

    CustomMutex logMutex;
    CustomMutex filterMutex;
    CustomConditionVariable cv;

    std::queue<std::string> logQueue;
    std::vector<std::string> filters;

    void monitorFileChanges();
    void processNewLines();
    void processLogs();
    bool shouldProcessLine(const std::string& line);

public:
    explicit CustomLogAnalyzer(const std::string& logFilePath);
    ~CustomLogAnalyzer();

    void start();
    void stop();
    void addFilter(const std::string& pattern);
    void removeFilter(const std::string& pattern);
    std::vector<std::string> search(const std::string& query);
    void updateLogFile(const std::string& newLogFilePath);
};

#endif // CUSTOM_LOG_ANALYZER_H
