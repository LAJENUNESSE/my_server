#include "WebSocketMetricsHandler.h"
#include <sstream>

namespace net {

WebSocketMetricsHandler::WebSocketMetricsHandler(std::shared_ptr<WebSocketManager> wsManager, 
                                                 std::shared_ptr<base::ICacheService> cacheService,
                                                 std::chrono::milliseconds pollInterval)
    : wsManager_(wsManager), cacheService_(cacheService), pollInterval_(pollInterval) {
    if (!wsManager_) {
        throw std::invalid_argument("WebSocketManager cannot be null");
    }
    if (!cacheService_) {
        throw std::invalid_argument("CacheService cannot be null");
    }
    
    LOG_INFO_JSON("WebSocketMetricsHandler initialized", {
        {"component", "WebSocketMetricsHandler"},
        {"poll_interval_ms", static_cast<int>(pollInterval_.count())}
    });
}

WebSocketMetricsHandler::~WebSocketMetricsHandler() {
    stop();
}

void WebSocketMetricsHandler::start() {
    if (running_.load()) {
        LOG_WARN_JSON("WebSocketMetricsHandler already running", {
            {"component", "WebSocketMetricsHandler"}
        });
        return;
    }
    
    running_.store(true);
    
    // 启动订阅线程（目前使用轮询方式）
    subscribeThread_ = std::thread(&WebSocketMetricsHandler::subscribeLoop, this);
    
    LOG_INFO_JSON("WebSocketMetricsHandler started", {
        {"component", "WebSocketMetricsHandler"}
    });
}

void WebSocketMetricsHandler::stop() {
    if (!running_.load()) {
        return;
    }
    
    running_.store(false);
    
    if (subscribeThread_.joinable()) {
        subscribeThread_.join();
    }
    
    LOG_INFO_JSON("WebSocketMetricsHandler stopped", {
        {"component", "WebSocketMetricsHandler"}
    });
}

bool WebSocketMetricsHandler::isRunning() const {
    return running_.load();
}

void WebSocketMetricsHandler::subscribeLoop() {
    // 使用轮询方式获取指标数据（简化版本）
    // 在真实的Redis pub/sub实现中，这里会是一个阻塞的订阅循环

    while (running_.load()) {
        try {
            pollMetrics();
        } catch (const std::exception& e) {
            LOG_ERROR_JSON("Failed to poll metrics", {
                {"component", "WebSocketMetricsHandler"},
                {"error", e.what()}
            });
        }

        // 精确的睡眠控制
        auto nextPoll = std::chrono::steady_clock::now() + pollInterval_;
        while (running_.load() && std::chrono::steady_clock::now() < nextPoll) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
}

void WebSocketMetricsHandler::pollMetrics() {
    // 从Redis获取最新的指标数据
    auto metricsData = cacheService_->get(METRICS_KEY);
    
    if (metricsData.has_value()) {
        // 广播给所有WebSocket客户端
        broadcastToClients(metricsData.value());
        
        LOG_DEBUG_JSON("Metrics broadcasted to WebSocket clients", {
            {"component", "WebSocketMetricsHandler"},
            {"data_size", metricsData.value().length()}
        });
    } else {
        LOG_DEBUG_JSON("No metrics data available", {
            {"component", "WebSocketMetricsHandler"}
        });
    }
}

void WebSocketMetricsHandler::handleRedisMessage(const std::string& channel, const std::string& message) {
    // 处理Redis pub/sub消息（当前版本中未使用）
    if (channel == METRICS_CHANNEL) {
        broadcastToClients(message);
        
        LOG_DEBUG_JSON("Redis message received and broadcasted", {
            {"component", "WebSocketMetricsHandler"},
            {"channel", channel},
            {"message_size", message.length()}
        });
    }
}

void WebSocketMetricsHandler::broadcastToClients(const std::string& message) {
    if (!wsManager_) {
        LOG_ERROR_JSON("WebSocketManager is null", {
            {"component", "WebSocketMetricsHandler"}
        });
        return;
    }
    
    try {
        // 创建WebSocket消息
        WebSocketMessage wsMessage(WebSocketMessageType::TEXT, message);
        
        // 广播给所有连接的客户端
        wsManager_->broadcastMessage(wsMessage);
        
        LOG_DEBUG_JSON("Message broadcasted successfully", {
            {"component", "WebSocketMetricsHandler"},
            {"message_size", message.length()}
        });
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to broadcast message", {
            {"component", "WebSocketMetricsHandler"},
            {"error", e.what()}
        });
    }
}

} // namespace net
