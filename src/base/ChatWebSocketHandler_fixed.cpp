#include "ChatWebSocketHandler.h"
#include "StructuredLogger.h"
#include "TraceContext.h"
#include <chrono>
#include <algorithm>

namespace chat {

ChatWebSocketHandler::ChatWebSocketHandler()
    : isInitialized_(false)
    , messageCallback_(nullptr)
{
}

ChatWebSocketHandler::~ChatWebSocketHandler() {
    if (heartbeatTimer_) {
        heartbeatTimer_->cancel();
    }
}

bool ChatWebSocketHandler::initialize() {
    if (isInitialized_) {
        return true;
    }

    LOG_INFO_JSON("Initializing ChatWebSocketHandler", {
        {"component", "ChatWebSocketHandler"},
        {"action", "initialize"}
    });

    // 注册WebSocket回调
    if (webSocketManager_) {
        auto callbacks = getCallbacks();
        webSocketManager_->setCallbacks(callbacks);
    }

    // 启动心跳定时器
    startHeartbeatTimer();

    isInitialized_ = true;
    
    LOG_INFO_JSON("ChatWebSocketHandler initialized successfully", {
        {"component", "ChatWebSocketHandler"},
        {"status", "initialized"}
    });
    
    return true;
}

net::WebSocketCallbacks ChatWebSocketHandler::getCallbacks() {
    net::WebSocketCallbacks callbacks;
    
    callbacks.onOpen = [this](std::shared_ptr<net::WebSocketConnection> conn) {
        this->onConnectionOpen(conn);
    };
    
    callbacks.onMessage = [this](std::shared_ptr<net::WebSocketConnection> conn, 
                                const net::WebSocketMessage& msg) {
        this->onMessageReceived(conn, msg);
    };
    
    callbacks.onClose = [this](std::shared_ptr<net::WebSocketConnection> conn, 
                              net::WebSocketCloseCode code, const std::string& reason) {
        this->onConnectionClose(conn, code, reason);
    };
    
    callbacks.onError = [this](std::shared_ptr<net::WebSocketConnection> conn, 
                              const std::string& error) {
        this->onConnectionError(conn, error);
    };
    
    return callbacks;
}

void ChatWebSocketHandler::setWebSocketManager(std::shared_ptr<net::WebSocketManager> manager) {
    webSocketManager_ = manager;
}

void ChatWebSocketHandler::setMessageCallback(MessageCallback callback) {
    messageCallback_ = callback;
}

void ChatWebSocketHandler::onConnectionOpen(std::shared_ptr<net::WebSocketConnection> connection) {
    base::TraceGuard guard(base::TraceIdGenerator::generateTraceId());
    
    std::string connectionId = connection->getId();
    
    LOG_INFO_JSON("New WebSocket connection opened", {
        {"component", "ChatWebSocketHandler"},
        {"connectionId", connectionId},
        {"clientAddress", connection->getRemoteAddress()}
    });
    
    // 创建用户连接信息
    ChatUserConnection userConn;
    userConn.connection = connection;
    userConn.isAuthenticated = false;
    userConn.lastHeartbeat = std::chrono::steady_clock::now();
    userConn.connectionTime = std::chrono::system_clock::now();
    
    {
        std::lock_guard<std::mutex> lock(connectionsMutex_);
        connections_[connectionId] = userConn;
    }
    
    // 发送欢迎消息，要求用户认证
    nlohmann::json welcomeMsg = {
        {"type", "auth_required"},
        {"message", "Please authenticate to use chat service"},
        {"timestamp", std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count()}
    };
    
    connection->send(welcomeMsg.dump());
}

void ChatWebSocketHandler::onMessageReceived(std::shared_ptr<net::WebSocketConnection> connection, 
                                            const net::WebSocketMessage& message) {
    base::TraceGuard guard(base::TraceIdGenerator::generateTraceId());
    
    std::string connectionId = connection->getId();
    
    try {
        nlohmann::json msgJson = nlohmann::json::parse(message.payload);
        std::string messageType = msgJson.value("type", "");
        
        if (messageType == "auth") {
            handleUserAuth(connection, msgJson);
        } else if (messageType == "chat_message") {
            handleChatMessage(connectionId, msgJson);
        } else if (messageType == "heartbeat") {
            handleHeartbeat(connectionId);
        } else {
            LOG_WARN_JSON("Unknown message type received", {
                {"component", "ChatWebSocketHandler"},
                {"connectionId", connectionId},
                {"messageType", messageType}
            });
            
            nlohmann::json errorResponse = {
                {"type", "error"},
                {"message", "Unknown message type"},
                {"timestamp", std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::system_clock::now().time_since_epoch()).count()}
            };
            connection->send(errorResponse.dump());
        }
    } catch (const nlohmann::json::exception& e) {
        LOG_ERROR_JSON("Failed to parse WebSocket message", {
            {"component", "ChatWebSocketHandler"},
            {"connectionId", connectionId},
            {"error", e.what()},
            {"payload", message.payload}
        });
        
        nlohmann::json errorResponse = {
            {"type", "error"},
            {"message", "Invalid JSON format"},
            {"timestamp", std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count()}
        };
        connection->send(errorResponse.dump());
    }
}

void ChatWebSocketHandler::onConnectionClose(std::shared_ptr<net::WebSocketConnection> connection,
                                            net::WebSocketCloseCode code, const std::string& reason) {
    base::TraceGuard guard(base::TraceIdGenerator::generateTraceId());
    
    std::string connectionId = connection->getId();
    std::string userId;
    
    {
        std::lock_guard<std::mutex> lock(connectionsMutex_);
        auto it = connections_.find(connectionId);
        if (it != connections_.end()) {
            userId = it->second.userId;
            connections_.erase(it);
        }
    }
    
    if (!userId.empty()) {
        {
            std::lock_guard<std::mutex> lock(userConnectionsMutex_);
            userConnections_.erase(userId);
        }
        
        LOG_INFO_JSON("User disconnected", {
            {"component", "ChatWebSocketHandler"},
            {"userId", userId},
            {"connectionId", connectionId},
            {"code", static_cast<int>(code)},
            {"reason", reason}
        });
    } else {
        LOG_INFO_JSON("Unauthenticated connection closed", {
            {"component", "ChatWebSocketHandler"},
            {"connectionId", connectionId},
            {"code", static_cast<int>(code)},
            {"reason", reason}
        });
    }
}

void ChatWebSocketHandler::onConnectionError(std::shared_ptr<net::WebSocketConnection> connection,
                                           const std::string& error) {
    LOG_ERROR_JSON("WebSocket connection error", {
        {"component", "ChatWebSocketHandler"},
        {"connectionId", connection->getId()},
        {"error", error}
    });
}

bool ChatWebSocketHandler::sendMessageToUser(const std::string& userId, const nlohmann::json& message) {
    std::lock_guard<std::mutex> lock(userConnectionsMutex_);
    auto it = userConnections_.find(userId);
    if (it != userConnections_.end()) {
        try {
            it->second->send(message.dump());
            return true;
        } catch (const std::exception& e) {
            LOG_ERROR_JSON("Failed to send message to user", {
                {"component", "ChatWebSocketHandler"},
                {"userId", userId},
                {"error", e.what()}
            });
        }
    }
    return false;
}

void ChatWebSocketHandler::handleChatMessage(const std::string& connectionId, const nlohmann::json& message) {
    try {
        LOG_INFO_JSON("Processing chat message", {
            {"component", "ChatWebSocketHandler"},
            {"connectionId", connectionId},
            {"messageType", message.value("type", "")}
        });
        
        // 验证用户是否已认证
        std::string userId;
        {
            std::lock_guard<std::mutex> lock(connectionsMutex_);
            auto it = connections_.find(connectionId);
            if (it == connections_.end() || !it->second.isAuthenticated) {
                LOG_WARN_JSON("Unauthenticated user tried to send message", {
                    {"component", "ChatWebSocketHandler"},
                    {"connectionId", connectionId}
                });
                return;
            }
            userId = it->second.userId;
        }
        
        // 调用消息处理回调
        if (messageCallback_) {
            messageCallback_(userId, message);
        }
        
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to handle chat message", {
            {"component", "ChatWebSocketHandler"},
            {"connectionId", connectionId},
            {"error", e.what()}
        });
    }
}

void ChatWebSocketHandler::handleUserAuth(std::shared_ptr<net::WebSocketConnection> connection,
                                         const nlohmann::json& authData) {
    std::string connectionId = connection->getId();
    
    try {
        std::string userId = authData.value("userId", "");
        std::string token = authData.value("token", "");
        
        if (userId.empty()) {
            LOG_WARN_JSON("Authentication failed: missing userId", {
                {"component", "ChatWebSocketHandler"},
                {"connectionId", connectionId}
            });
            
            nlohmann::json errorResponse = {
                {"type", "auth_error"},
                {"message", "User ID is required"},
                {"timestamp", std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::system_clock::now().time_since_epoch()).count()}
            };
            connection->send(errorResponse.dump());
            return;
        }
        
        // TODO: 实际的token验证逻辑
        bool authSuccess = !token.empty(); // 简化的验证
        
        if (authSuccess) {
            {
                std::lock_guard<std::mutex> lock(connectionsMutex_);
                auto it = connections_.find(connectionId);
                if (it != connections_.end()) {
                    it->second.isAuthenticated = true;
                    it->second.userId = userId;
                }
            }
            
            {
                std::lock_guard<std::mutex> lock(userConnectionsMutex_);
                userConnections_[userId] = connection;
            }
            
            LOG_INFO_JSON("User authenticated successfully", {
                {"component", "ChatWebSocketHandler"},
                {"userId", userId},
                {"connectionId", connectionId}
            });
        } else {
            LOG_WARN_JSON("User authentication failed", {
                {"component", "ChatWebSocketHandler"},
                {"userId", userId},
                {"connectionId", connectionId}
            });
        }
        
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Authentication error", {
            {"component", "ChatWebSocketHandler"},
            {"connectionId", connectionId},
            {"error", e.what()}
        });
    }
}

void ChatWebSocketHandler::handleHeartbeat(const std::string& connectionId) {
    std::lock_guard<std::mutex> lock(connectionsMutex_);
    auto it = connections_.find(connectionId);
    if (it != connections_.end()) {
        it->second.lastHeartbeat = std::chrono::steady_clock::now();
    }
}

bool ChatWebSocketHandler::isUserOnline(const std::string& userId) const {
    std::lock_guard<std::mutex> lock(userConnectionsMutex_);
    return userConnections_.find(userId) != userConnections_.end();
}

std::vector<std::string> ChatWebSocketHandler::getOnlineUsers() const {
    std::vector<std::string> users;
    std::lock_guard<std::mutex> lock(userConnectionsMutex_);
    
    users.reserve(userConnections_.size());
    for (const auto& pair : userConnections_) {
        users.push_back(pair.first);
    }
    
    return users;
}

void ChatWebSocketHandler::startHeartbeatTimer() {
    // TODO: 实现心跳定时器
    // 这里需要使用实际的定时器实现
}

void ChatWebSocketHandler::checkHeartbeats() {
    auto now = std::chrono::steady_clock::now();
    const auto timeout = std::chrono::seconds(60); // 60秒超时
    
    std::vector<std::string> timeoutConnections;
    
    {
        std::lock_guard<std::mutex> lock(connectionsMutex_);
        for (const auto& pair : connections_) {
            if (now - pair.second.lastHeartbeat > timeout) {
                timeoutConnections.push_back(pair.first);
            }
        }
    }
    
    // 关闭超时连接
    for (const std::string& connectionId : timeoutConnections) {
        std::lock_guard<std::mutex> lock(connectionsMutex_);
        auto it = connections_.find(connectionId);
        if (it != connections_.end()) {
            LOG_WARN_JSON("User connection timeout", {
                {"component", "ChatWebSocketHandler"},
                {"connectionId", connectionId},
                {"userId", it->second.userId}
            });
            
            // 关闭连接
            if (it->second.connection) {
                it->second.connection->close(net::WebSocketCloseCode::NORMAL, "Heartbeat timeout");
            }
        }
    }
}

} // namespace chat
