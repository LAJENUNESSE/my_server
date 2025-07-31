#include "MetricsService.h"
#include "spdlog/spdlog.h"
#include <sstream>
#include <iomanip>
#include <fstream>
#include <algorithm>

namespace base {

// ============================================================================
// CounterMetric Implementation
// ============================================================================

std::string CounterMetric::getPrometheusFormat(const std::string& name) const {
    std::ostringstream oss;
    oss << name << " " << std::fixed << std::setprecision(0) << getValue();
    return oss.str();
}

// ============================================================================
// GaugeMetric Implementation  
// ============================================================================

std::string GaugeMetric::getPrometheusFormat(const std::string& name) const {
    std::ostringstream oss;
    oss << name << " " << std::fixed << std::setprecision(2) << getValue();
    return oss.str();
}

// ============================================================================
// HistogramMetric Implementation
// ============================================================================

HistogramMetric::HistogramMetric() : sum_(0), count_(0) {
    // 定义默认的bucket边界 (单位：毫秒)
    buckets_ = {1, 5, 10, 25, 50, 100, 250, 500, 1000, 2500, 5000, 10000};
    bucketCounts_.resize(buckets_.size() + 1, 0); // +1 for +Inf bucket
}

void HistogramMetric::observe(double value) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    sum_ += value;
    count_++;
    
    // 更新bucket计数
    for (size_t i = 0; i < buckets_.size(); ++i) {
        if (value <= buckets_[i]) {
            bucketCounts_[i]++;
        }
    }
    // +Inf bucket总是增加
    bucketCounts_[buckets_.size()]++;
}

std::string HistogramMetric::getPrometheusFormat(const std::string& name) const {
    std::ostringstream oss;
    std::lock_guard<std::mutex> lock(mutex_);
    
    // 输出bucket数据
    for (size_t i = 0; i < buckets_.size(); ++i) {
        oss << name << "_bucket{le=\"" << buckets_[i] << "\"} " << bucketCounts_[i] << "\n";
    }
    oss << name << "_bucket{le=\"+Inf\"} " << bucketCounts_[buckets_.size()] << "\n";
    
    // 输出sum和count
    oss << name << "_sum " << std::fixed << std::setprecision(2) << sum_ << "\n";
    oss << name << "_count " << count_;
    
    return oss.str();
}

// ============================================================================
// MetricsService Implementation
// ============================================================================

const size_t MetricsService::MAX_REQUEST_TIMESTAMPS = 3600;

MetricsService::MetricsService() 
    : startTime_(std::chrono::steady_clock::now()) {
    // 初始化核心指标
    initializeCoreMetrics();
    
    spdlog::info("MetricsService initialized with real-time monitoring support");
}

std::shared_ptr<CounterMetric> MetricsService::registerCounter(const std::string& name, const std::string& help) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto counter = std::make_shared<CounterMetric>();
    metrics_[name] = {counter, help};
    
    spdlog::debug("Registered counter metric: {}", name);
    return counter;
}

std::shared_ptr<GaugeMetric> MetricsService::registerGauge(const std::string& name, const std::string& help) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto gauge = std::make_shared<GaugeMetric>();
    metrics_[name] = {gauge, help};
    
    spdlog::debug("Registered gauge metric: {}", name);
    return gauge;
}

std::shared_ptr<HistogramMetric> MetricsService::registerHistogram(const std::string& name, const std::string& help) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto histogram = std::make_shared<HistogramMetric>();
    metrics_[name] = {histogram, help};
    
    spdlog::debug("Registered histogram metric: {}", name);
    return histogram;
}

std::string MetricsService::getPrometheusMetrics() const {
    std::ostringstream oss;
    std::lock_guard<std::mutex> lock(mutex_);
    
    for (const auto& [name, info] : metrics_) {
        // 输出HELP注释
        oss << "# HELP " << name << " " << info.help << "\n";
        
        // 输出TYPE注释
        std::string type;
        switch (info.metric->getType()) {
            case MetricType::Counter:
                type = "counter";
                break;
            case MetricType::Gauge:
                type = "gauge";
                break;
            case MetricType::Histogram:
                type = "histogram";
                break;
        }
        oss << "# TYPE " << name << " " << type << "\n";
        
        // 输出指标数据
        oss << info.metric->getPrometheusFormat(name) << "\n";
        oss << "\n";
    }
    
    return oss.str();
}

nlohmann::json MetricsService::getMetricsAsJson() const {
    auto now = std::chrono::system_clock::now();
    auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()).count();
    
    auto uptimeSeconds = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::steady_clock::now() - startTime_).count();
    
    nlohmann::json metrics = {
        {"timestamp", timestamp},
        {"server_info", {
            {"name", "my_server"},
            {"version", "3.0.0"},
            {"uptime_seconds", uptimeSeconds},
            {"build", "Phase7-RealTimeMonitoring"}
        }},
        {"http_metrics", {
            {"total_requests", httpRequestsTotal_ ? httpRequestsTotal_->getValue() : 0.0},
            {"active_connections", httpConnectionsActive_ ? httpConnectionsActive_->getValue() : 0.0},
            {"requests_per_second", getCurrentQPS()},
            {"average_response_time_ms", calculateAverageResponseTime()},
            {"status_codes", {
                {"2xx_success", successRequests_.load()},
                {"4xx_client_error", clientErrors_.load()},
                {"5xx_server_error", serverErrors_.load()}
            }},
            {"endpoints", getEndpointMetrics()}
        }},
        {"system_metrics", {
            {"memory_usage_mb", getCurrentMemoryUsage()},
            {"cpu_usage_percent", getCurrentCPUUsage()}
        }},
        {"websocket_metrics", {
            {"active_connections", wsConnections_.load()},
            {"messages_sent", wsMessagesSent_.load()},
            {"messages_received", wsMessagesReceived_.load()}
        }}
    };
    
    return metrics;
}

double MetricsService::getCurrentQPS() const {
    std::lock_guard<std::mutex> lock(qpsMutex_);
    
    // 清理过期的时间戳（从const方法中移除修改操作）
    auto now = std::chrono::steady_clock::now();
    auto cutoff = now - std::chrono::seconds(60);
    
    // 计算符合条件的时间戳数量，不修改容器
    int validRequests = 0;
    for (const auto& timestamp : recentRequestTimestamps_) {
        if (timestamp >= cutoff) {
            validRequests++;
        }
    }
    
    return validRequests / 60.0;
}

nlohmann::json MetricsService::getEndpointMetrics() const {
    std::lock_guard<std::mutex> lock(endpointMutex_);
    
    nlohmann::json endpoints = nlohmann::json::array();
    
    for (const auto& [endpoint, stats] : endpointStats_) {
        auto avgDuration = stats.requestCount > 0 ? 
            stats.totalDuration / stats.requestCount : 0.0;
            
        auto lastAccessedTimestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
            stats.lastAccessed.time_since_epoch()).count();
        
        nlohmann::json statusCodeStats = nlohmann::json::object();
        for (const auto& [code, count] : stats.statusCodes) {
            statusCodeStats[std::to_string(code)] = count;
        }
        
        endpoints.push_back({
            {"path", endpoint},
            {"request_count", stats.requestCount},
            {"avg_duration_ms", avgDuration},
            {"total_duration_ms", stats.totalDuration},
            {"last_accessed", lastAccessedTimestamp},
            {"status_codes", statusCodeStats}
        });
    }
    
    return endpoints;
}

void MetricsService::cleanupOldTimestamps() {
    auto now = std::chrono::steady_clock::now();
    auto cutoff = now - std::chrono::seconds(60);
    
    while (!recentRequestTimestamps_.empty() && 
           recentRequestTimestamps_.front() < cutoff) {
        recentRequestTimestamps_.pop_front();
    }
}

double MetricsService::calculateAverageResponseTime() const {
    if (!httpRequestDuration_) return 0.0;
    
    auto count = httpRequestDuration_->getCount();
    if (count == 0) return 0.0;
    
    return httpRequestDuration_->getSum() / count;
}

double MetricsService::getCurrentMemoryUsage() const {
    // 更健壮的内存使用量获取（Linux /proc/self/statm）
    // 在生产环境中应该使用更精确的方法或系统API
    try {
        std::ifstream file("/proc/self/statm");
        long residentPages = 0;
        if (file >> std::ws >> residentPages) {
            long pageSize = sysconf(_SC_PAGESIZE); // 获取页面大小（字节）
            double memMB = (residentPages * pageSize) / (1024.0 * 1024.0); // 转换为MB
            return memMB;
        }
    } catch (const std::exception& e) {
        spdlog::warn("Failed to read memory usage: {}", e.what());
    }
    return 0.0; // 失败时返回0
}

double MetricsService::getCurrentCPUUsage() const {
    // 简化的CPU使用率计算（基于 /proc/stat）
    // 在生产环境中应该使用更精确的方法
    static auto lastTime = std::chrono::steady_clock::now();
    static long long lastIdleTime = 0;
    static long long lastTotalTime = 0;
    
    try {
        std::ifstream file("/proc/stat");
        std::string line;
        
        if (std::getline(file, line) && line.substr(0, 3) == "cpu") {
            std::istringstream iss(line);
double MetricsService::getCurrentCPUUsage() const {
    // 简化的CPU使用率计算（基于 /proc/stat）
    // 在生产环境中应该使用更精确的方法
    std::lock_guard<std::mutex> lock(cpuUsageMutex_);
    try {
        std::ifstream file("/proc/stat");
        std::string line;
        
        if (std::getline(file, line) && line.substr(0, 3) == "cpu") {
            std::istringstream iss(line);
            std::string cpu;
            long long user, nice, system, idle, iowait, irq, softirq, steal;
            
            iss >> cpu >> user >> nice >> system >> idle >> iowait >> irq >> softirq >> steal;
            
            long long totalTime = user + nice + system + idle + iowait + irq + softirq + steal;
            long long idleTime = idle + iowait;
            
            auto now = std::chrono::steady_clock::now();
            auto timeDiff = std::chrono::duration_cast<std::chrono::milliseconds>(
                now - lastCPUTime_).count();
            
            if (timeDiff > 1000 && lastCPUTotalTime_ > 0) { // 更新间隔至少1秒
                long long totalDiff = totalTime - lastCPUTotalTime_;
                long long idleDiff = idleTime - lastCPUIdleTime_;
                
                if (totalDiff > 0) {
                    double cpuUsage = (1.0 - (double)idleDiff / totalDiff) * 100.0;
                    
                    lastCPUTime_ = now;
                    lastCPUIdleTime_ = idleTime;
                    lastCPUTotalTime_ = totalTime;
                    
                    return std::max(0.0, std::min(100.0, cpuUsage));
                }
            }
            
            // 首次调用或时间间隔太短时更新基础值
            if (lastCPUTotalTime_ == 0 || timeDiff < 1000) {
                lastCPUTime_ = now;
                lastCPUIdleTime_ = idleTime;
void MetricsService::recordHttpRequest(const std::string& method, const std::string& path, 
                                     int statusCode, double duration) {
    // 确保核心指标已初始化
    if (!httpRequestsTotal_) {
        initializeCoreMetrics();
    }
    
    // 记录请求总数
    httpRequestsTotal_->increment();
    
    // 记录请求耗时
    httpRequestDuration_->observe(duration);
    
    // 记录QPS统计
    {
        std::lock_guard<std::mutex> lock(qpsMutex_);
        recentRequestTimestamps_.push_back(std::chrono::steady_clock::now());
        
        // 定期清理过期数据（每100个请求清理一次）
        if (recentRequestTimestamps_.size() % 100 == 0) {
            auto now = std::chrono::steady_clock::now();
            auto cutoff = now - std::chrono::seconds(60);
            
            while (!recentRequestTimestamps_.empty() && 
                   recentRequestTimestamps_.front() < cutoff) {
                recentRequestTimestamps_.pop_front();
            }
        }
        
        // 限制队列大小，避免内存泄漏
        if (recentRequestTimestamps_.size() > MAX_REQUEST_TIMESTAMPS) { // 最多保留1小时的数据
            recentRequestTimestamps_.pop_front();
        }
    }
    
    // 记录状态码统计
    if (statusCode >= 200 && statusCode < 300) {
        successRequests_++;
    } else if (statusCode >= 400 && statusCode < 500) {
        clientErrors_++;
    } else if (statusCode >= 500) {
        serverErrors_++;
    }
    
    // 记录端点统计
    std::string endpoint = method + " " + path;
    {
        std::lock_guard<std::mutex> lock(endpointMutex_);
        auto& stats = endpointStats_[endpoint];
        stats.requestCount++;
        stats.totalDuration += duration;
        stats.lastAccessed = std::chrono::steady_clock::now();
        stats.statusCodes[statusCode]++;
    }
    
    spdlog::debug("Recorded HTTP request: {} {} -> {} ({}ms)", method, path, statusCode, duration);
}
        initializeCoreMetrics();
    }
    
    httpConnectionsActive_->increment();
    spdlog::debug("Recorded new connection, active: {}", httpConnectionsActive_->getValue());
}

void MetricsService::recordDisconnection() {
    if (!httpConnectionsActive_) {
        initializeCoreMetrics();
    }
    
    httpConnectionsActive_->decrement();
    spdlog::debug("Recorded disconnection, active: {}", httpConnectionsActive_->getValue());
}

void MetricsService::initializeCoreMetrics() {
    if (!httpRequestsTotal_) {
        httpRequestsTotal_ = registerCounter("http_requests_total", "Total number of HTTP requests");
    }
    
    if (!httpConnectionsActive_) {
        httpConnectionsActive_ = registerGauge("http_connections_active", "Number of active HTTP connections");
    }
    
    if (!httpRequestDuration_) {
        httpRequestDuration_ = registerHistogram("http_request_duration_ms", "HTTP request duration in milliseconds");
    }
    
    spdlog::info("Core metrics initialized");
}

} // namespace base
