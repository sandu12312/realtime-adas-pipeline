#include "ThreadWorker.h"

#include <pthread.h>
#include <cstdio>

ThreadWorker::ThreadWorker(std::string name, int priority)
    : name_(std::move(name)), priority_(priority) {}

ThreadWorker::~ThreadWorker() {
    stop();
    join();
}

void ThreadWorker::start() {
    running_.store(true);
    thread_ = std::thread(&ThreadWorker::thread_func, this);
}

void ThreadWorker::stop() {
    running_.store(false);
}

void ThreadWorker::join() {
    if (thread_.joinable())
        thread_.join();
}

void ThreadWorker::thread_func() {
    apply_priority();
    while (running_.load()) {
        if (!work()) break;
    }
}

void ThreadWorker::apply_priority() {
    sched_param param{};
    param.sched_priority = priority_;
    int ret = pthread_setschedparam(pthread_self(), SCHED_FIFO, &param);
    if (ret != 0) {
        // Commonly fails in WSL without CAP_SYS_NICE; not fatal.
        std::fprintf(stderr,
            "[INFO]    priority %2d for thread '%-10s' could not be set "
            "(need root or CAP_SYS_NICE)\n",
            priority_, name_.c_str());
    }
}
