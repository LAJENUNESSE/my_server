#pragma once

#include <atomic>
#include <string>
#include <unordered_map>
#include <mutex>
#include <chrono>
#include <memory>

namespace base {

/**
 * @brief 指标数据类型枚举
 */
enum class MetricType {
    Counter,    // 计数器：只能增加的数值
    Gauge,      // 仪表：可以任意变化的数值  
    Histogram   // 直方图：记录数值分布
};

/**
 * @brief 基础指标接口
 */
class IMetric {
public:
    virtual ~IMetric() = default;
    virtual MetricType getType() const = 0;
    virtual std::string getPrometheusFormat(const std::string& name) const = 0;
};

/**
 * @brief 计数器指标
 * 用于记录累计值，如请求总数、错误总数等
 */
class CounterMetric : public IMetric {
public:
    CounterMetric() : value_(0) {}
    
    void increment(double value = 1.0) {
        value_.fetch_add(value, std::memory_order_relaxed);
    }
    
    double getValue() const {
        return value_.load(std::memory_order_relaxed);
    }
    
    MetricType getType() const override {
        return MetricType::Counter;
    }
    
    std::string getPrometheusFormat(const std::string& name) const override;

private:
    std::atomic<double> value_;
};

/**
 * @brief 仪表指标
 * 用于记录当前值，如当前连接数、内存使用量等
 */
class GaugeMetric : public IMetric {
public:
    GaugeMetric() : value_(0) {}
    
    void set(double value) {
        value_.store(value, std::memory_order_relaxed);
    }
    
    void increment(double value = 1.0) {
        value_.fetch_add(value, std::memory_order_relaxed);
    }
    
    void decrement(double value = 1.0) {
        value_.fetch_sub(value, std::memory_order_relaxed);
    }
    
    double getValue() const {
        return value_.load(std::memory_order_relaxed);
    }
    
    MetricType getType() const override {
        return MetricType::Gauge;
    }
    
    std::string getPrometheusFormat(const std::string& name) const override;

private:
    std::atomic<double> value_;
};

/**
 * @brief 简化的直方图指标
 * 记录数值分布，用于响应时间、请求大小等
 */
class HistogramMetric : public IMetric {
public:
    HistogramMetric();
    
    void observe(double value);
    
    double getSum() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return sum_;
    }
    
    uint64_t getCount() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return count_;
    }
    
    MetricType getType() const override {
        return MetricType::Histogram;
    }
    
    std::string getPrometheusFormat(const std::string& name) const override;

private:
    mutable std::mutex mutex_;
    double sum_;
    uint64_t count_;
    std::vector<double> buckets_;
    std::vector<uint64_t> bucketCounts_;
};

/**
 * @brief 指标服务
 * 负责收集、存储和导出应用指标
 */
class MetricsService {
public:
    MetricsService() = default;
    ~MetricsService() = default;

    // 禁止拷贝和移动
    MetricsService(const MetricsService&) = delete;
    MetricsService& operator=(const MetricsService&) = delete;
    MetricsService(MetricsService&&) = delete;
    MetricsService& operator=(MetricsService&&) = delete;

    /**
     * @brief 注册计数器指标
     * @param name 指标名称
     * @param help 指标说明
     * @return 计数器指标的共享指针
     */
    std::shared_ptr<CounterMetric> registerCounter(const std::string& name, const std::string& help);

    /**
     * @brief 注册仪表指标
     * @param name 指标名称
     * @param help 指标说明
     * @return 仪表指标的共享指针
     */
    std::shared_ptr<GaugeMetric> registerGauge(const std::string& name, const std::string& help);

    /**
     * @brief 注册直方图指标
     * @param name 指标名称
     * @param help 指标说明
     * @return 直方图指标的共享指针
     */
    std::shared_ptr<HistogramMetric> registerHistogram(const std::string& name, const std::string& help);

    /**
     * @brief 获取Prometheus格式的指标数据
     * @return 所有指标的Prometheus格式字符串
     */
    std::string getPrometheusMetrics() const;

    /**
     * @brief 记录HTTP请求
     * @param method HTTP方法
     * @param path 请求路径
     * @param statusCode 响应状态码
     * @param duration 请求处理时间(毫秒)
     */
    void recordHttpRequest(const std::string& method, const std::string& path, 
                          int statusCode, double duration);

    /**
     * @brief 记录新的连接
     */
    void recordConnection();

    /**
     * @brief 记录连接断开
     */
    void recordDisconnection();

private:
    mutable std::mutex mutex_;
    
    struct MetricInfo {
        std::shared_ptr<IMetric> metric;
        std::string help;
    };
    
    std::unordered_map<std::string, MetricInfo> metrics_;

    // 预定义的核心指标
    std::shared_ptr<CounterMetric> httpRequestsTotal_;
    std::shared_ptr<GaugeMetric> httpConnectionsActive_;
    std::shared_ptr<HistogramMetric> httpRequestDuration_;

    void initializeCoreMetrics();
};

} // namespace base
