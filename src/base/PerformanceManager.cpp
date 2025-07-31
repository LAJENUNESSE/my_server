#include "PerformanceManager.h"
#include <spdlog/spdlog.h>
#include <fmt/format.h>
#include <sstream>

PerformanceManager::PerformanceManager() 
    : httpOptimizer_(std::make_unique<HttpPerformanceOptimizer>()),
      cpuOptimizer_(std::make_unique<CpuAffinityOptimizer>()) {
    
    initStartTime_ = std::chrono::system_clock::now();
    stats_.optimizationStartTime = initStartTime_;
}

bool PerformanceManager::initialize(int ioThreadCount, int businessThreadCount) {
    auto startTime = std::chrono::high_resolution_clock::now();
    
    spdlog::info("=== Phase 6.4 性能优化初始化开始 ===");
    spdlog::info("I/O线程数: {}, 业务线程数: {}", ioThreadCount, businessThreadCount);
    
    // 初始化CPU优化器统计
    stats_.cpuCoreCount = cpuOptimizer_->getCpuCoreCount();
    
    // 计算最优的CPU核心分配
    calculateOptimalCoreAllocation(ioThreadCount, businessThreadCount);
    
    auto endTime = std::chrono::high_resolution_clock::now();
    stats_.totalOptimizationTimeMs = 
        std::chrono::duration<double, std::milli>(endTime - startTime).count();
    
    spdlog::info("性能优化初始化完成，耗时: {:.2f}ms", stats_.totalOptimizationTimeMs);
    return true;
}

void PerformanceManager::optimizeIoThread(std::thread& thread, int threadIndex) {
    if (threadIndex < ioThreadCores_.size()) {
        int coreId = ioThreadCores_[threadIndex];
        if (cpuOptimizer_->setThreadAffinity(thread, coreId)) {
            stats_.ioThreadsOptimized++;
            spdlog::debug("I/O线程 {} 绑定到CPU核心 {}", threadIndex, coreId);
        }
    }
}

void PerformanceManager::optimizeBusinessThread(std::thread& thread, int threadIndex) {
    if (threadIndex < businessThreadCores_.size()) {
        int coreId = businessThreadCores_[threadIndex];
        if (cpuOptimizer_->setThreadAffinity(thread, coreId)) {
            stats_.businessThreadsOptimized++;
            spdlog::debug("业务线程 {} 绑定到CPU核心 {}", threadIndex, coreId);
        }
    }
}

PerformanceManager::PerformanceStats PerformanceManager::getPerformanceStats() const {
    auto currentStats = stats_;
    
    // 获取HTTP优化器统计
    auto httpStats = httpOptimizer_->getStats();
    currentStats.httpCacheHits = httpStats.cacheHits;
    currentStats.httpCacheMisses = httpStats.cacheMisses;
    currentStats.avgResponseBuildTimeMs = httpStats.avgResponseBuildTimeMs;
    
    return currentStats;
}

std::string PerformanceManager::generateOptimizationReport() const {
    std::ostringstream report;
    auto stats = getPerformanceStats();
    
    report << "\n=== Phase 6.4 性能优化报告 ===\n";
    report << "优化开始时间: " << std::chrono::duration_cast<std::chrono::seconds>(
        stats.optimizationStartTime.time_since_epoch()).count() << "\n";
    report << "初始化耗时: " << stats.totalOptimizationTimeMs << "ms\n\n";
    
    report << "📊 CPU优化统计:\n";
    report << "  系统CPU核心数: " << stats.cpuCoreCount << "\n";
    report << "  已优化I/O线程: " << stats.ioThreadsOptimized << "\n";
    report << "  已优化业务线程: " << stats.businessThreadsOptimized << "\n\n";
    
    report << "🚀 HTTP优化统计:\n";
    report << "  缓存命中: " << stats.httpCacheHits << "\n";
    report << "  缓存未命中: " << stats.httpCacheMisses << "\n";
    if (stats.httpCacheHits + stats.httpCacheMisses > 0) {
        double hitRate = (double)stats.httpCacheHits / 
                        (stats.httpCacheHits + stats.httpCacheMisses) * 100.0;
        report << "  缓存命中率: " << hitRate << "%\n";
    }
    report << "  平均响应构建时间: " << stats.avgResponseBuildTimeMs << "ms\n\n";
    
    report << "💡 优化建议:\n";
    if (stats.httpCacheHits == 0 && stats.httpCacheMisses > 0) {
        report << "  - HTTP缓存未被有效利用，建议检查缓存策略\n";
    }
    if (stats.ioThreadsOptimized == 0) {
        report << "  - I/O线程未设置CPU亲和性，可能影响性能\n";
    }
    if (stats.businessThreadsOptimized == 0) {
        report << "  - 业务线程未设置CPU亲和性，可能影响性能\n";
    }
    
    return report.str();
}

void PerformanceManager::calculateOptimalCoreAllocation(int ioThreadCount, int businessThreadCount, double ioCoreRatio /* = 0.5 */) {
    int totalCores = stats_.cpuCoreCount;

    // 允许配置I/O核心比例，默认0.5
    if (ioCoreRatio < 0.0) ioCoreRatio = 0.0;
    if (ioCoreRatio > 1.0) ioCoreRatio = 1.0;

    int ioCores = std::min(ioThreadCount, static_cast<int>(totalCores * ioCoreRatio));
    if (ioCores == 0) ioCores = 1;

    ioThreadCores_.clear();
    for (int i = 0; i < ioCores; ++i) {
        ioThreadCores_.push_back(i);
    }

    // 为业务线程分配剩余核心
    int businessCoreStart = ioCores;
    int availableBusinessCores = totalCores - businessCoreStart;
    int actualBusinessCores = std::min(businessThreadCount, availableBusinessCores);

    businessThreadCores_.clear();
    for (int i = 0; i < actualBusinessCores; ++i) {
        businessThreadCores_.push_back(businessCoreStart + i);
    }

    spdlog::info("CPU核心分配策略 (I/O核心比例: {:.2f}):", ioCoreRatio);

    std::string ioThreadsStr;
    for (size_t i = 0; i < ioThreadCores_.size(); ++i) {
        if (i > 0) ioThreadsStr += ", ";
        ioThreadsStr += std::to_string(ioThreadCores_[i]);
    }
    spdlog::info("  I/O线程核心: [{}]", ioThreadsStr);

    std::string businessThreadsStr;
    for (size_t i = 0; i < businessThreadCores_.size(); ++i) {
        if (i > 0) businessThreadsStr += ", ";
        businessThreadsStr += std::to_string(businessThreadCores_[i]);
    }
    spdlog::info("  业务线程核心: [{}]", businessThreadsStr);
}
