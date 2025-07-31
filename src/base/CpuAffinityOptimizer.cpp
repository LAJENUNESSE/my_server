#include "CpuAffinityOptimizer.h"
#include <spdlog/spdlog.h>
#include <fmt/format.h>
#include <pthread.h>
#include <unistd.h>
#include <cstring>

CpuAffinityOptimizer::CpuAffinityOptimizer() {
    cpuCoreCount_ = std::thread::hardware_concurrency();
    if (cpuCoreCount_ == 0) {
        cpuCoreCount_ = sysconf(_SC_NPROCESSORS_ONLN);
    }
    
    spdlog::info("CPU核心数量: {}", cpuCoreCount_);
}

bool CpuAffinityOptimizer::setThreadAffinity(std::thread& thread, int coreId) {
    if (coreId < 0 || coreId >= cpuCoreCount_) {
        spdlog::error("无效的CPU核心ID: {}, 可用范围: 0-{}", coreId, cpuCoreCount_ - 1);
        return false;
    }
    
    return setAffinityInternal(thread.native_handle(), coreId);
}

bool CpuAffinityOptimizer::setCurrentThreadAffinity(int coreId) {
    if (coreId < 0 || coreId >= cpuCoreCount_) {
        spdlog::error("无效的CPU核心ID: {}, 可用范围: 0-{}", coreId, cpuCoreCount_ - 1);
        return false;
    }
    
    return setAffinityInternal(pthread_self(), coreId);
}

int CpuAffinityOptimizer::getCpuCoreCount() const {
    return cpuCoreCount_;
}

std::vector<int> CpuAffinityOptimizer::setupEventLoopAffinity(int threadCount) {
    std::vector<int> coreIds;
    
    // EventLoop线程使用前半部分CPU核心
    int maxCores = std::min(threadCount, cpuCoreCount_ / 2);
    if (maxCores == 0) maxCores = 1;
    
    for (int i = 0; i < maxCores; ++i) {
        coreIds.push_back(i);
    }
    
    std::string coreIdsStr;
    for (size_t i = 0; i < coreIds.size(); ++i) {
        if (i > 0) coreIdsStr += ", ";
        coreIdsStr += std::to_string(coreIds[i]);
    }
    spdlog::info("EventLoop线程将使用CPU核心: {}", coreIdsStr);
    return coreIds;
}

std::vector<int> CpuAffinityOptimizer::setupBusinessThreadAffinity(int threadCount, int startCoreId) {
    std::vector<int> coreIds;
    
    // 业务线程使用后半部分CPU核心
    int availableCores = cpuCoreCount_ - startCoreId;
    int actualThreads = std::min(threadCount, availableCores);
    
    for (int i = 0; i < actualThreads; ++i) {
        int coreId = startCoreId + i;
        if (coreId < cpuCoreCount_) {
            coreIds.push_back(coreId);
        }
    }
    
    std::string coreIdsStr;
    for (size_t i = 0; i < coreIds.size(); ++i) {
        if (i > 0) coreIdsStr += ", ";
        coreIdsStr += std::to_string(coreIds[i]);
    }
    spdlog::info("业务线程将使用CPU核心: {}", coreIdsStr);
    return coreIds;
}

std::vector<int> CpuAffinityOptimizer::getCurrentThreadAffinity() const {
    std::vector<int> boundCores;
    
    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    
    if (pthread_getaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset) == 0) {
        for (int i = 0; i < cpuCoreCount_; ++i) {
            if (CPU_ISSET(i, &cpuset)) {
                boundCores.push_back(i);
            }
        }
    } else {
        char errbuf[128];
        strerror_r(errno, errbuf, sizeof(errbuf));
        spdlog::error("获取线程CPU亲和性失败: {}", errbuf);
    }
    
    return boundCores;
}

bool CpuAffinityOptimizer::setAffinityInternal(pthread_t tid, int coreId) {
    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    CPU_SET(coreId, &cpuset);
    
    int result = pthread_setaffinity_np(tid, sizeof(cpu_set_t), &cpuset);
    if (result != 0) {
        spdlog::error("设置线程CPU亲和性失败: {} (核心ID: {})", strerror(result), coreId);
        return false;
    }
    
    spdlog::debug("成功将线程绑定到CPU核心: {}", coreId);
    return true;
}
