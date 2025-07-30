#include "PerformanceBenchmark.h"
#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>
#include <fstream>
#include <algorithm>
#include <numeric>
#include <future>
#include <iomanip>
#include <sys/resource.h>
#include <unistd.h>

PerformanceBenchmark::PerformanceBenchmark(const std::string& testName)
    : testName_(testName), concurrency_(10), totalRequests_(1000), 
      serverUrl_("http://localhost:9999") {
    curl_global_init(CURL_GLOBAL_DEFAULT);
}

void PerformanceBenchmark::setTestParameters(size_t concurrency, size_t totalRequests, 
                                           const std::string& serverUrl) {
    concurrency_ = concurrency;
    totalRequests_ = totalRequests;
    serverUrl_ = serverUrl;
}

struct CurlResponse {
    std::string data;
    size_t bytesReceived = 0;
    
    static size_t WriteCallback(void* contents, size_t size, size_t nmemb, CurlResponse* response) {
        size_t totalSize = size * nmemb;
        response->data.append(static_cast<char*>(contents), totalSize);
        response->bytesReceived += totalSize;
        return totalSize;
    }
};

void PerformanceBenchmark::performSingleRequest(const std::string& method, 
                                               const std::string& path, 
                                               const std::string& body) {
    CURL* curl = curl_easy_init();
    if (!curl) {
        failureCount_++;
        return;
    }

    std::string url = serverUrl_ + path;
    CurlResponse response;
    
    auto startTime = std::chrono::high_resolution_clock::now();
    
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, CurlResponse::WriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    
    if (method == "POST") {
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.c_str());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, body.length());
        
        struct curl_slist* headers = nullptr;
        headers = curl_slist_append(headers, "Content-Type: application/json");
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    }
    
    CURLcode res = curl_easy_perform(curl);
    
    auto endTime = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(endTime - startTime);
    double responseTimeMs = duration.count() / 1000.0;
    
    long responseCode;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &responseCode);
    
    if (res == CURLE_OK && responseCode >= 200 && responseCode < 300) {
        successCount_++;
        bytesReceived_ += response.bytesReceived;
        bytesSent_ += body.length();
        
        std::lock_guard<std::mutex> lock(responseTimesMutex_);
        responseTimes_.push_back(responseTimeMs);
    } else {
        failureCount_++;
    }
    
    curl_easy_cleanup(curl);
}

PerformanceResult PerformanceBenchmark::runHttpGetTest(const std::string& path) {
    spdlog::info("开始HTTP GET性能测试: {}", path);
    
    // 重置统计数据
    responseTimes_.clear();
    successCount_ = 0;
    failureCount_ = 0;
    bytesReceived_ = 0;
    bytesSent_ = 0;
    
    startResourceMonitoring();
    
    auto startTime = std::chrono::high_resolution_clock::now();
    
    // 创建并发任务
    std::vector<std::future<void>> futures;
    size_t requestsPerThread = totalRequests_ / concurrency_;
    
    for (size_t i = 0; i < concurrency_; ++i) {
        size_t threadRequests = (i == concurrency_ - 1) ? 
            totalRequests_ - (requestsPerThread * (concurrency_ - 1)) : requestsPerThread;
            
        futures.push_back(std::async(std::launch::async, [this, path, threadRequests]() {
            for (size_t j = 0; j < threadRequests; ++j) {
                performSingleRequest("GET", path);
            }
        }));
    }
    
    // 等待所有任务完成
    for (auto& future : futures) {
        future.wait();
    }
    
    auto endTime = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime);
    
    stopResourceMonitoring();
    
    // 计算结果
    PerformanceResult result;
    result.testName = testName_ + " - HTTP GET " + path;
    result.totalRequests = totalRequests_;
    result.durationSeconds = duration.count() / 1000.0;
    result.successCount = successCount_.load();
    result.failureCount = failureCount_.load();
    result.successRate = (double)result.successCount / result.totalRequests * 100.0;
    result.qps = result.successCount / result.durationSeconds;
    result.totalBytesReceived = bytesReceived_.load();
    result.totalBytesSent = bytesSent_.load();
    result.avgThroughputMBps = (result.totalBytesReceived + result.totalBytesSent) / 
                              (1024.0 * 1024.0 * result.durationSeconds);
    
    // 计算响应时间统计
    if (!responseTimes_.empty()) {
        std::sort(responseTimes_.begin(), responseTimes_.end());
        result.minResponseTimeMs = responseTimes_.front();
        result.maxResponseTimeMs = responseTimes_.back();
        result.avgResponseTimeMs = std::accumulate(responseTimes_.begin(), responseTimes_.end(), 0.0) / responseTimes_.size();
        result.p95ResponseTimeMs = calculatePercentile(responseTimes_, 0.95);
        result.p99ResponseTimeMs = calculatePercentile(responseTimes_, 0.99);
    }
    
    // 计算资源使用统计
    if (!cpuSamples_.empty()) {
        result.avgCpuUsage = std::accumulate(cpuSamples_.begin(), cpuSamples_.end(), 0.0) / cpuSamples_.size();
    }
    if (!memorySamples_.empty()) {
        result.maxMemoryUsageMB = *std::max_element(memorySamples_.begin(), memorySamples_.end());
    }
    
    spdlog::info("HTTP GET测试完成 - QPS: {:.2f}, 平均响应时间: {:.2f}ms, 成功率: {:.2f}%",
                 result.qps, result.avgResponseTimeMs, result.successRate);
    
    return result;
}

PerformanceResult PerformanceBenchmark::runHttpPostTest(const std::string& path, const std::string& jsonBody) {
    spdlog::info("开始HTTP POST性能测试: {}", path);
    
    // 重置统计数据
    responseTimes_.clear();
    successCount_ = 0;
    failureCount_ = 0;
    bytesReceived_ = 0;
    bytesSent_ = 0;
    
    startResourceMonitoring();
    
    auto startTime = std::chrono::high_resolution_clock::now();
    
    // 创建并发任务
    std::vector<std::future<void>> futures;
    size_t requestsPerThread = totalRequests_ / concurrency_;
    
    for (size_t i = 0; i < concurrency_; ++i) {
        size_t threadRequests = (i == concurrency_ - 1) ? 
            totalRequests_ - (requestsPerThread * (concurrency_ - 1)) : requestsPerThread;
            
        futures.push_back(std::async(std::launch::async, [this, path, jsonBody, threadRequests]() {
            for (size_t j = 0; j < threadRequests; ++j) {
                performSingleRequest("POST", path, jsonBody);
            }
        }));
    }
    
    // 等待所有任务完成
    for (auto& future : futures) {
        future.wait();
    }
    
    auto endTime = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime);
    
    stopResourceMonitoring();
    
    // 计算结果（与GET测试类似）
    PerformanceResult result;
    result.testName = testName_ + " - HTTP POST " + path;
    result.totalRequests = totalRequests_;
    result.durationSeconds = duration.count() / 1000.0;
    result.successCount = successCount_.load();
    result.failureCount = failureCount_.load();
    result.successRate = (double)result.successCount / result.totalRequests * 100.0;
    result.qps = result.successCount / result.durationSeconds;
    result.totalBytesReceived = bytesReceived_.load();
    result.totalBytesSent = bytesSent_.load();
    result.avgThroughputMBps = (result.totalBytesReceived + result.totalBytesSent) / 
                              (1024.0 * 1024.0 * result.durationSeconds);
    
    // 计算响应时间统计
    if (!responseTimes_.empty()) {
        std::sort(responseTimes_.begin(), responseTimes_.end());
        result.minResponseTimeMs = responseTimes_.front();
        result.maxResponseTimeMs = responseTimes_.back();
        result.avgResponseTimeMs = std::accumulate(responseTimes_.begin(), responseTimes_.end(), 0.0) / responseTimes_.size();
        result.p95ResponseTimeMs = calculatePercentile(responseTimes_, 0.95);
        result.p99ResponseTimeMs = calculatePercentile(responseTimes_, 0.99);
    }
    
    // 计算资源使用统计
    if (!cpuSamples_.empty()) {
        result.avgCpuUsage = std::accumulate(cpuSamples_.begin(), cpuSamples_.end(), 0.0) / cpuSamples_.size();
    }
    if (!memorySamples_.empty()) {
        result.maxMemoryUsageMB = *std::max_element(memorySamples_.begin(), memorySamples_.end());
    }
    
    spdlog::info("HTTP POST测试完成 - QPS: {:.2f}, 平均响应时间: {:.2f}ms, 成功率: {:.2f}%",
                 result.qps, result.avgResponseTimeMs, result.successRate);
    
    return result;
}

void PerformanceBenchmark::startResourceMonitoring() {
    monitoring_ = true;
    cpuSamples_.clear();
    memorySamples_.clear();
    
    monitorThread_ = std::thread([this]() {
        while (monitoring_) {
            double cpu = getCurrentCpuUsage();
            double memory = getCurrentMemoryUsageMB();
            
            {
                std::lock_guard<std::mutex> lock(resourceMutex_);
                cpuSamples_.push_back(cpu);
                memorySamples_.push_back(memory);
            }
            
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    });
}

void PerformanceBenchmark::stopResourceMonitoring() {
    monitoring_ = false;
    if (monitorThread_.joinable()) {
        monitorThread_.join();
    }
}

double PerformanceBenchmark::calculatePercentile(const std::vector<double>& times, double percentile) {
    if (times.empty()) return 0.0;
    
    size_t index = static_cast<size_t>((times.size() - 1) * percentile);
    return times[index];
}

double PerformanceBenchmark::getCurrentCpuUsage() {
    static auto lastTime = std::chrono::steady_clock::now();
    static long lastTotalTicks = 0;
    static long lastIdleTicks = 0;
    
    std::ifstream proc_stat("/proc/stat");
    if (!proc_stat.is_open()) return 0.0;
    
    std::string line;
    std::getline(proc_stat, line);
    
    std::istringstream iss(line);
    std::string cpu;
    long user, nice, system, idle, iowait, irq, softirq, steal;
    iss >> cpu >> user >> nice >> system >> idle >> iowait >> irq >> softirq >> steal;
    
    long totalTicks = user + nice + system + idle + iowait + irq + softirq + steal;
    long idleTicks = idle + iowait;
    
    auto currentTime = std::chrono::steady_clock::now();
    auto timeDiff = std::chrono::duration_cast<std::chrono::milliseconds>(currentTime - lastTime);
    
    double cpuUsage = 0.0;
    if (timeDiff.count() > 100 && lastTotalTicks > 0) { // 至少100ms间隔
        long totalDiff = totalTicks - lastTotalTicks;
        long idleDiff = idleTicks - lastIdleTicks;
        
        if (totalDiff > 0) {
            cpuUsage = 100.0 * (1.0 - (double)idleDiff / totalDiff);
        }
        
        lastTime = currentTime;
        lastTotalTicks = totalTicks;
        lastIdleTicks = idleTicks;
    }
    
    return cpuUsage;
}

double PerformanceBenchmark::getCurrentMemoryUsageMB() {
    struct rusage usage;
    getrusage(RUSAGE_SELF, &usage);
    return usage.ru_maxrss / 1024.0; // KB to MB
}

std::string PerformanceBenchmark::generateReport(const std::vector<PerformanceResult>& results) {
    std::ostringstream report;
    
    report << "# 性能测试报告\n\n";
    report << "测试时间: " << std::chrono::system_clock::now().time_since_epoch().count() << "\n";
    report << "测试环境: " << serverUrl_ << "\n\n";
    
    for (const auto& result : results) {
        report << "## " << result.testName << "\n\n";
        report << "| 指标 | 值 |\n";
        report << "|------|----|\n";
        report << "| 总请求数 | " << result.totalRequests << " |\n";
        report << "| 测试时长 | " << std::fixed << std::setprecision(2) << result.durationSeconds << "s |\n";
        report << "| QPS | " << std::fixed << std::setprecision(2) << result.qps << " |\n";
        report << "| 成功率 | " << std::fixed << std::setprecision(2) << result.successRate << "% |\n";
        report << "| 平均响应时间 | " << std::fixed << std::setprecision(2) << result.avgResponseTimeMs << "ms |\n";
        report << "| P95响应时间 | " << std::fixed << std::setprecision(2) << result.p95ResponseTimeMs << "ms |\n";
        report << "| P99响应时间 | " << std::fixed << std::setprecision(2) << result.p99ResponseTimeMs << "ms |\n";
        report << "| 最大响应时间 | " << std::fixed << std::setprecision(2) << result.maxResponseTimeMs << "ms |\n";
        report << "| 平均CPU使用 | " << std::fixed << std::setprecision(1) << result.avgCpuUsage << "% |\n";
        report << "| 最大内存使用 | " << std::fixed << std::setprecision(1) << result.maxMemoryUsageMB << "MB |\n";
        report << "| 平均吞吐量 | " << std::fixed << std::setprecision(2) << result.avgThroughputMBps << "MB/s |\n\n";
    }
    
    return report.str();
}

void PerformanceBenchmark::saveResultsToFile(const std::vector<PerformanceResult>& results, 
                                            const std::string& filename) {
    nlohmann::json jsonResults;
    
    for (const auto& result : results) {
        nlohmann::json jsonResult;
        jsonResult["testName"] = result.testName;
        jsonResult["totalRequests"] = result.totalRequests;
        jsonResult["durationSeconds"] = result.durationSeconds;
        jsonResult["qps"] = result.qps;
        jsonResult["successRate"] = result.successRate;
        jsonResult["avgResponseTimeMs"] = result.avgResponseTimeMs;
        jsonResult["p95ResponseTimeMs"] = result.p95ResponseTimeMs;
        jsonResult["p99ResponseTimeMs"] = result.p99ResponseTimeMs;
        jsonResult["maxResponseTimeMs"] = result.maxResponseTimeMs;
        jsonResult["avgCpuUsage"] = result.avgCpuUsage;
        jsonResult["maxMemoryUsageMB"] = result.maxMemoryUsageMB;
        jsonResult["avgThroughputMBps"] = result.avgThroughputMBps;
        
        jsonResults.push_back(jsonResult);
    }
    
    std::ofstream file(filename);
    file << jsonResults.dump(4);
    file.close();
    
    spdlog::info("性能测试结果已保存到: {}", filename);
}
