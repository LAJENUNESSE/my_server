#include "MetricsService.h"
#include "spdlog/spdlog.h"
#include <sstream>
#include <iomanip>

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
    
    spdlog::debug("Recorded HTTP request: {} {} -> {} ({}ms)", method, path, statusCode, duration);
}

void MetricsService::recordConnection() {
    if (!httpConnectionsActive_) {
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
