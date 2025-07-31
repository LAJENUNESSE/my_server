#include "MetricsPublisher.h"
#include <sstream>

namespace base {

MetricsPublisher::MetricsPublisher(std::shared_ptr<MetricsService> metricsService, 
                                 std::shared_ptr<ICacheService> cacheService)
    : metricsService_(metricsService), cacheService_(cacheService) {
    if (!metricsService_) {
        throw std::invalid_argument("MetricsService cannot be null");
    }
    if (!cacheService_) {
        throw std::invalid_argument("CacheService cannot be null");
    }
    
    LOG_INFO_JSON("MetricsPublisher initialized", {
        {"component", "MetricsPublisher"}
    });
}

MetricsPublisher::~MetricsPublisher() {
    stopPublishing();
}

void MetricsPublisher::startPublishing(int intervalMs) {
    if (running_.load()) {
        LOG_WARN_JSON("MetricsPublisher already running", {
            {"component", "MetricsPublisher"}
        });
        return;
    }
    
    intervalMs_ = intervalMs;
    running_.store(true);
    
    publishThread_ = std::thread(&MetricsPublisher::publishLoop, this, intervalMs);
    
    LOG_INFO_JSON("MetricsPublisher started", {
        {"component", "MetricsPublisher"},
        {"interval_ms", intervalMs}
    });
}

void MetricsPublisher::stopPublishing() {
    if (!running_.load()) {
        return;
    }
    
    running_.store(false);
    
    if (publishThread_.joinable()) {
        publishThread_.join();
    }
    
    LOG_INFO_JSON("MetricsPublisher stopped", {
        {"component", "MetricsPublisher"}
    });
}

bool MetricsPublisher::isRunning() const {
    return running_.load();
}

void MetricsPublisher::publishLoop(int intervalMs) {
    auto interval = std::chrono::milliseconds(intervalMs);
    
    while (running_.load()) {
        try {
            publishMetrics();
        } catch (const std::exception& e) {
            LOG_ERROR_JSON("Failed to publish metrics", {
                {"component", "MetricsPublisher"},
                {"error", e.what()}
            });
        }
        
        // 使用更精确的睡眠方式
        auto nextPublish = std::chrono::steady_clock::now() + interval;
        while (running_.load() && std::chrono::steady_clock::now() < nextPublish) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
}

void MetricsPublisher::publishMetrics() {
    // 获取JSON格式的指标数据
    auto metrics = metricsService_->getMetricsAsJson();
    
    // 将JSON转换为字符串
    std::string metricsStr = metrics.dump();
    
    // 发布到Redis频道
    // 注意：这里使用了简化的发布方式，实际的Redis pub/sub需要特殊的连接
    // 现在先使用set操作作为演示，后续需要实现真正的publish功能
    std::string key = "current_metrics";
    bool success = cacheService_->set(key, metricsStr, 60); // 60秒过期
    
    if (success) {
        LOG_DEBUG_JSON("Metrics published successfully", {
            {"component", "MetricsPublisher"},
            {"metrics_size", metricsStr.length()},
            {"channel", METRICS_CHANNEL}
        });
    } else {
        LOG_ERROR_JSON("Failed to publish metrics to Redis", {
            {"component", "MetricsPublisher"},
            {"channel", METRICS_CHANNEL}
        });
    }
}

} // namespace base
