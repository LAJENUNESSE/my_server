#include "gtest/gtest.h"
#include "base/thread_pool/ThreadPool.h"
#include <numeric>

// 测试基本任务入队和结果获取
TEST(ThreadPoolTest, BasicEnqueueAndGet)
{
    ThreadPool pool(2);
    auto future = pool.enqueue([]
                               { return 42; });
    EXPECT_EQ(future.get(), 42);
}

// 测试多个任务的并发执行和结果汇总
TEST(ThreadPoolTest, MultipleTasksSum)
{
    ThreadPool pool(4);
    std::vector<std::future<int>> futures;
    const int num_tasks = 10;

    for (int i = 0; i < num_tasks; ++i)
    {
        futures.emplace_back(pool.enqueue([i]
                                          { return i; }));
    }

    int sum = 0;
    for (auto &f : futures)
    {
        sum += f.get();
    }

    // 0 + 1 + ... + 9 = 45
    EXPECT_EQ(sum, 45);
}

// 测试提交无返回值的任务
TEST(ThreadPoolTest, VoidFunction)
{
    ThreadPool pool(1);
    std::promise<void> promise;
    std::future<void> future = promise.get_future();

    pool.enqueue([&promise]
                 { promise.set_value(); });

    // 等待任务执行完毕，超时时间为 2 秒
    auto status = future.wait_for(std::chrono::seconds(2));
    EXPECT_EQ(status, std::future_status::ready);
}