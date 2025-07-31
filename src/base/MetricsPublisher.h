#pragma once

#include "MetricsService.h"
#include "CacheService.h"
#include "StructuredLogger.h"
#include <memory>
#include <atomic>
#include <thread>
#include <chrono>

namespace base {

/**
 * @brief 指标发布器
 * 
 * 架构决策:
 * 1. 理由: 需要一个专门的类负责定期发布指标到Redis，与监控和WebSocket逻辑解耦
 * 2. 备选方案评估: 考虑过直接在MetricsService中添加发布功能，但会导致职责混乱
 * 
 * 负责定期收集指标数据并发布到Redis的metrics_channel频道
 * 实现与消费端（WebSocket）的完全解耦
 */
class MetricsPublisher {
public:
    /**
     * @brief 构造函数
     * @param metricsService 指标服务
     * @param cacheService 缓存服务（Redis）
     */
    MetricsPublisher(std::shared_ptr<MetricsService> metricsService, 
                    std::shared_ptr<ICacheService> cacheService);
    
    /**
     * @brief 析构函数
     */
    ~MetricsPublisher();

    // 禁止拷贝和移动
    MetricsPublisher(const MetricsPublisher&) = delete;
    MetricsPublisher& operator=(const MetricsPublisher&) = delete;
    MetricsPublisher(MetricsPublisher&&) = delete;
    MetricsPublisher& operator=(MetricsPublisher&&) = delete;

    /**
     * @brief 开始发布指标
     * @param intervalMs 发布间隔（毫秒），默认1000ms
     */
    void startPublishing(int intervalMs = 1000);

    /**
     * @brief 停止发布指标
     */
    void stopPublishing();

    /**
     * @brief 检查是否正在运行
     * @return true if publishing is active
     */
    bool isRunning() const;

private:
    std::shared_ptr<MetricsService> metricsService_;
    std::shared_ptr<ICacheService> cacheService_;
    std::atomic<bool> running_{false};
    std::thread publishThread_;
    int intervalMs_{1000};
    
    static constexpr const char* METRICS_CHANNEL = "metrics_channel";

    /**
     * @brief 发布循环主函数
     * @param intervalMs 发布间隔
     */
    void publishLoop(int intervalMs);

    /**
     * @brief 发布单次指标数据
     */
    void publishMetrics();
};

} // namespace base
