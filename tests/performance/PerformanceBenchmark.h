#pragma once

#include <chrono>
#include <vector>
#include <string>
#include <memory>
#include <functional>
#include <map>
#include <thread>
#include <atomic>
#include <mutex>

/**
 * @brief 性能测试结果数据结构
 */
struct PerformanceResult {
    std::string testName;
    size_t totalRequests;
    double durationSeconds;
    double avgResponseTimeMs;
    double minResponseTimeMs;
    double maxResponseTimeMs;
    double p95ResponseTimeMs;
    double p99ResponseTimeMs;
    double qps;
    size_t successCount;
    size_t failureCount;
    double successRate;
    
    // 系统资源使用情况
    double avgCpuUsage;
    double maxMemoryUsageMB;
    size_t peakConnectionCount;
    
    // 网络统计
    size_t totalBytesReceived;
    size_t totalBytesSent;
    double avgThroughputMBps;
};

/**
 * @brief 性能测试基准框架
 */
class PerformanceBenchmark {
public:
    PerformanceBenchmark(const std::string& testName);
    ~PerformanceBenchmark() = default;

    /**
     * @brief 设置测试参数
     */
    void setTestParameters(size_t concurrency, size_t totalRequests, 
                          const std::string& serverUrl);

    /**
     * @brief 执行HTTP GET测试
     */
    PerformanceResult runHttpGetTest(const std::string& path);

    /**
     * @brief 执行HTTP POST测试
     */
    PerformanceResult runHttpPostTest(const std::string& path, const std::string& jsonBody);

    /**
     * @brief 执行WebSocket连接测试
     */
    PerformanceResult runWebSocketTest(const std::string& path, size_t messagesPerConnection);

    /**
     * @brief 执行长连接保持测试
     */
    PerformanceResult runKeepAliveTest(const std::string& path, size_t requestsPerConnection);

    /**
     * @brief 执行内存分配测试
     */
    PerformanceResult runMemoryAllocationTest();

    /**
     * @brief 生成测试报告
     */
    std::string generateReport(const std::vector<PerformanceResult>& results);

    /**
     * @brief 保存结果到JSON文件
     */
    void saveResultsToFile(const std::vector<PerformanceResult>& results, 
                          const std::string& filename);

private:
    std::string testName_;
    size_t concurrency_;
    size_t totalRequests_;
    std::string serverUrl_;
    
    // 性能统计数据
    std::vector<double> responseTimes_;
    std::atomic<size_t> successCount_{0};
    std::atomic<size_t> failureCount_{0};
    std::atomic<size_t> bytesReceived_{0};
    std::atomic<size_t> bytesSent_{0};
    std::mutex responseTimesMutex_;
    
    // 系统资源监控
    std::atomic<bool> monitoring_{false};
    std::thread monitorThread_;
    std::vector<double> cpuSamples_;
    std::vector<double> memorySamples_;
    std::mutex resourceMutex_;

    /**
     * @brief 执行单个HTTP请求
     */
    void performSingleRequest(const std::string& method, const std::string& path, 
                             const std::string& body = "");

    /**
     * @brief 启动系统资源监控
     */
    void startResourceMonitoring();

    /**
     * @brief 停止系统资源监控
     */
    void stopResourceMonitoring();

    /**
     * @brief 计算百分位数响应时间
     */
    double calculatePercentile(const std::vector<double>& times, double percentile);

    /**
     * @brief 获取当前CPU使用率
     */
    double getCurrentCpuUsage();

    /**
     * @brief 获取当前内存使用量（MB）
     */
    double getCurrentMemoryUsageMB();
};
