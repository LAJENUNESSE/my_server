#pragma once

#include "net/WebSocketManager.h"
#include "base/CacheService.h"
#include "base/StructuredLogger.h"
#include <memory>
#include <atomic>
#include <thread>
#include <chrono>

namespace net {

/**
 * @brief WebSocket指标处理器
 * 
 * 架构决策:
 * 1. 理由: 专门负责从Redis订阅指标数据并广播给WebSocket客户端，职责单一
 * 2. 备选方案评估: 考虑过在WebSocketManager中直接集成，但会增加耦合度
 * 
 * 负责：
 * - 从Redis订阅metrics_channel频道
 * - 将接收到的指标数据实时广播给所有连接的WebSocket客户端
 * - 处理客户端连接和断开事件
 */
class WebSocketMetricsHandler {
public:
    /**
     * @brief 构造函数
     * @param wsManager WebSocket管理器
     * @param cacheService 缓存服务（Redis）
     * @param pollInterval 轮询间隔（默认1秒）
     */
    WebSocketMetricsHandler(std::shared_ptr<WebSocketManager> wsManager, 
                           std::shared_ptr<base::ICacheService> cacheService,
                           std::chrono::milliseconds pollInterval = std::chrono::milliseconds(1000));
    
    /**
     * @brief 析构函数
     */
    ~WebSocketMetricsHandler();

    // 禁止拷贝和移动
    WebSocketMetricsHandler(const WebSocketMetricsHandler&) = delete;
    WebSocketMetricsHandler& operator=(const WebSocketMetricsHandler&) = delete;
    WebSocketMetricsHandler(WebSocketMetricsHandler&&) = delete;
    WebSocketMetricsHandler& operator=(WebSocketMetricsHandler&&) = delete;

    /**
     * @brief 启动处理器
     */
    void start();

    /**
     * @brief 停止处理器
     */
    void stop();

    /**
     * @brief 检查是否正在运行
     * @return true if handler is active
     */
    bool isRunning() const;

private:
    std::shared_ptr<WebSocketManager> wsManager_;
    std::shared_ptr<base::ICacheService> cacheService_;
    std::chrono::milliseconds pollInterval_;
    std::atomic<bool> running_{false};
    std::thread subscribeThread_;
    
    static constexpr const char* METRICS_CHANNEL = "metrics_channel";
    static constexpr const char* METRICS_KEY = "current_metrics";

    /**
     * @brief Redis订阅循环
     */
    void subscribeLoop();

    /**
     * @brief 处理从Redis接收到的指标消息
     * @param channel 频道名称
     * @param message 消息内容
     */
    void handleRedisMessage(const std::string& channel, const std::string& message);

    /**
     * @brief 广播消息给所有WebSocket客户端
     * @param message 要广播的消息
     */
    void broadcastToClients(const std::string& message);

    /**
     * @brief 定期轮询Redis获取最新指标（作为pub/sub的替代方案）
     */
    void pollMetrics();
};

} // namespace net
