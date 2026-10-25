#include "ThreadPool.h"
#include <spdlog/spdlog.h>

// 构造函数：初始化线程池并创建工作线程
ThreadPool::ThreadPool(size_t threads) : stop(false) {
    if (threads == 0) {
        throw std::invalid_argument("ThreadPool threads must be > 0");
    }

    for(size_t i = 0; i < threads; ++i) {
        workers.emplace_back([this] {
            for(;;) {
                std::function<void()> task;
                {
                    std::unique_lock<std::mutex> lock(this->queue_mutex);

                    // 线程等待，直到有任务或线程池停止
                    this->condition.wait(lock, [this]{ return this->stop || !this->tasks.empty(); });

                    if(this->stop && this->tasks.empty()) {
                        return;
                    }

                    task = std::move(this->tasks.front());
                    this->tasks.pop();
                }

                // 任务抛出的异常不允许逃出线程函数，否则 std::terminate 杀死整个进程
                try {
                    task();
                } catch (const std::exception& e) {
                    spdlog::error("ThreadPool task exception: {}", e.what());
                } catch (...) {
                    spdlog::error("ThreadPool task unknown exception");
                }
            }
        });
    }
}

// 析构函数：优雅地停止所有线程
ThreadPool::~ThreadPool() {
    {
        std::unique_lock<std::mutex> lock(queue_mutex);
        stop = true;
    }
    
    condition.notify_all();
    
    for(std::thread &worker : workers) {
        worker.join();
    }
}
