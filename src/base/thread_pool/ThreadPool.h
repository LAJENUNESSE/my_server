#pragma once

#include <vector>
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <future>
#include <functional>
#include <memory>
#include <stdexcept>

// 注意：此线程池实现当前未被项目使用。
// 项目中实际使用的是 EventLoopThreadPool，位于 src/net/EventLoopThreadPool.h
// 该通用线程池保留用于可能的未来扩展或特殊任务处理。

class ThreadPool
{
public:
    // 构造函数，创建指定数量的工作线程
    ThreadPool(size_t threads);
    // 析构函数，停止并销毁所有工作线程
    ~ThreadPool();

    // 任务入队模板方法
    template <class F, class... Args>
    auto enqueue(F &&f, Args &&...args) -> std::future<typename std::invoke_result<F, Args...>::type>;

private:
    std::vector<std::thread> workers;
    std::queue<std::function<void()>> tasks;

    std::mutex queue_mutex;
    std::condition_variable condition;
    bool stop;
};

// 将一个任务添加到队列中
template <class F, class... Args>
auto ThreadPool::enqueue(F &&f, Args &&...args) -> std::future<typename std::invoke_result<F, Args...>::type>
{
    using return_type = typename std::invoke_result<F, Args...>::type;

    // 创建一个 packaged_task，它可以封装函数以便稍后执行
    auto task = std::make_shared<std::packaged_task<return_type()>>(
        std::bind(std::forward<F>(f), std::forward<Args>(args)...));

    // 从 packaged_task 获取 future
    std::future<return_type> res = task->get_future();

    {
        std::unique_lock<std::mutex> lock(queue_mutex);

        // 如果线程池已停止，则不允许添加新任务
        if (stop)
        {
            throw std::runtime_error("enqueue on stopped ThreadPool");
        }

        // 将任务添加到队列
        tasks.emplace([task]()
                      { (*task)(); });
    }

    // 通知一个等待的线程
    condition.notify_one();
    return res;
}