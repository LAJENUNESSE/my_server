#pragma once

#include "net/HttpPerformanceOptimizer.h"
#include "CpuAffinityOptimizer.h"
#include <memory>
#include <chrono>

/**
 * @brief Phase 6.4 综合性能优化管理器
 * 
 * 统一管理所有性能优化措施：
 * - HTTP响应优化
 * - CPU亲和性设置
 * - 系统资源优化
 * - 性能监控和统计
 */
class PerformanceManager {
public:
    PerformanceManager();
    ~PerformanceManager() = default;

    /**
     * @brief 初始化所有性能优化
     * @param ioThreadCount I/O线程数量
     * @param businessThreadCount 业务线程数量
     * @return 初始化是否成功
     */
    bool initialize(int ioThreadCount, int businessThreadCount);

    /**
     * @brief 获取HTTP性能优化器
     */
    HttpPerformanceOptimizer* getHttpOptimizer() { return httpOptimizer_.get(); }

    /**
     * @brief 获取CPU亲和性优化器
     */
    CpuAffinityOptimizer* getCpuOptimizer() { return cpuOptimizer_.get(); }

    /**
     * @brief 为I/O线程设置CPU亲和性
     * @param threadId 线程对象引用
     * @param threadIndex 线程索引
     */
    void optimizeIoThread(std::thread& threadId, int threadIndex);

    /**
     * @brief 为业务线程设置CPU亲和性
     * @param threadId 线程对象引用
     * @param threadIndex 线程索引
     */
    void optimizeBusinessThread(std::thread& threadId, int threadIndex);

    /**
     * @brief 获取综合性能统计
     */
    struct PerformanceStats {
        // HTTP优化统计
        size_t httpCacheHits = 0;
        size_t httpCacheMisses = 0;
        double avgResponseBuildTimeMs = 0.0;
        
        // CPU优化统计
        int cpuCoreCount = 0;
        int ioThreadsOptimized = 0;
        int businessThreadsOptimized = 0;
        
        // 系统统计
        std::chrono::system_clock::time_point optimizationStartTime;
        double totalOptimizationTimeMs = 0.0;
    };

    PerformanceStats getPerformanceStats() const;

    /**
     * @brief 生成性能优化报告
     */
    std::string generateOptimizationReport() const;

private:
    std::unique_ptr<HttpPerformanceOptimizer> httpOptimizer_;
    std::unique_ptr<CpuAffinityOptimizer> cpuOptimizer_;
    
    // 性能统计
    mutable PerformanceStats stats_;
    std::chrono::system_clock::time_point initStartTime_;
    
    // CPU核心分配策略
    std::vector<int> ioThreadCores_;
    std::vector<int> businessThreadCores_;
    
    /**
     * @brief 计算最优的CPU核心分配
     */
    void calculateOptimalCoreAllocation(int ioThreadCount, int businessThreadCount, double ioCoreRatio = 0.5);
};
