#pragma once

#include <thread>
#include <vector>
#include <sched.h>

/**
 * @brief CPU亲和性优化器
 * 
 * 将工作线程绑定到特定的CPU核心，提升缓存局部性和性能
 */
class CpuAffinityOptimizer {
public:
    CpuAffinityOptimizer();
    ~CpuAffinityOptimizer() = default;

    /**
     * @brief 为线程设置CPU亲和性
     * @param thread 要设置的线程
     * @param coreId CPU核心ID
     * @return 设置是否成功
     */
    bool setThreadAffinity(std::thread& thread, int coreId);

    /**
     * @brief 为当前线程设置CPU亲和性
     * @param coreId CPU核心ID
     * @return 设置是否成功
     */
    bool setCurrentThreadAffinity(int coreId);

    /**
     * @brief 获取系统CPU核心数量
     * @return CPU核心数量
     */
    int getCpuCoreCount() const;

    /**
     * @brief 为EventLoop线程池设置CPU亲和性
     * @param threadCount 线程数量
     * @return 设置的核心ID列表
     */
    std::vector<int> setupEventLoopAffinity(int threadCount);

    /**
     * @brief 为业务线程池设置CPU亲和性
     * @param threadCount 线程数量
     * @param startCoreId 起始核心ID
     * @return 设置的核心ID列表
     */
    std::vector<int> setupBusinessThreadAffinity(int threadCount, int startCoreId);

    /**
     * @brief 检查当前线程的CPU亲和性
     * @return 绑定的CPU核心列表
     */
    std::vector<int> getCurrentThreadAffinity() const;

private:
    int cpuCoreCount_;
    
    /**
     * @brief 设置线程亲和性的内部实现
     * @param tid 线程ID
     * @param coreId CPU核心ID
     * @return 设置是否成功
     */
    bool setAffinityInternal(pthread_t tid, int coreId);
};
