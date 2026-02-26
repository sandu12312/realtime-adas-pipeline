#pragma once

#include <thread>
#include <string>
#include <atomic>

// Base class for a single pipeline stage running on its own thread.
// Subclass and override work() to implement the stage logic.
// The thread calls work() in a loop until it returns false or stop() is called.
class ThreadWorker {
public:
    // priority: POSIX realtime priority 1–99.
    // Requires CAP_SYS_NICE or root; failure is logged and ignored.
    ThreadWorker(std::string name, int priority);
    virtual ~ThreadWorker();

    void start();
    void stop();
    void join();

    const std::string& name()    const { return name_; }
    bool               running() const { return running_.load(); }

protected:
    // Called repeatedly while running_. Return false to exit the loop.
    virtual bool work() = 0;

    std::atomic<bool> running_{false};
    std::string       name_;

private:
    void thread_func();
    void apply_priority();

    std::thread thread_;
    int         priority_;
};
