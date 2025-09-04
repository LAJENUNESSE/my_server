#include "ChatWebSocketHandler.h"
#include "StructuredLogger.h"
#include "TraceContext.h"
#include <sstream>
#include <iomanip>
#include <chrono>
#include <random>

namespace chat {

// ChatMessage方法实现
nlohmann::json ChatMessage::toJson() const {
    nlohmann::json json;
    json["messageId"] = messageId;
    json["senderId"] = senderId;
    json["receiverId"] = receiverId;
    json["conversationId"] = conversationId;
    json["type"] = static_cast<int>(type);
    json["content"] = content;
    json["timestamp"] = timestamp;
    json["metadata"] = metadata;
    return json;
}

ChatMessage ChatMessage::fromJson(const nlohmann::json& json) {
    ChatMessage msg;
    msg.messageId = json.value("messageId", "");
    msg.senderId = json.value("senderId", "");
    msg.receiverId = json.value("receiverId", "");
    msg.conversationId = json.value("conversationId", "");
    msg.type = static_cast<ChatMessageType>(json.value("type", 0));
    msg.content = json.value("content", "");
    msg.timestamp = json.value("timestamp", "");
    msg.metadata = json.value("metadata", nlohmann::json::object());
    return msg;
}

// ChatWebSocketHandler实现
ChatWebSocketHandler::ChatWebSocketHandler()
    : initialized_(false)
    , heartbeatRunning_(false) {
}

ChatWebSocketHandler::~ChatWebSocketHandler() {
    if (heartbeatRunning_) {
        heartbeatRunning_ = false;
        if (heartbeatThread_.joinable()) {
            heartbeatThread_.join();
        }
    }
}

bool ChatWebSocketHandler::initialize() {
    if (initialized_) {
        return true;
    }

    LOG_INFO_JSON("Initializing ChatWebSocketHandler", {
        {"component", "ChatWebSocketHandler"},
        {"action", "initialize"}
    });

    if (!webSocketManager_) {
        LOG_ERROR_JSON("WebSocketManager not available", {
            {"component", "ChatWebSocketHandler"},
            {"error", "webSocketManager is null"}
        });
        return false;
    }

    initialized_ = true;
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

bool ChatWebSocketHandler::registerUserConnection(const std::string& userId, 
                                                  std::shared_ptr<net::WebSocketConnection> connection) {
    std::lock_guard<std::mutex> lock(connectionsMutex_);
    
    // 如果用户已有连接，先关闭旧连接
    auto it = userConnections_.find(userId);
    if (it != userConnections_.end()) {
        LOG_WARN_JSON("User already has active connection, closing old connection", {
            {"userId", userId},
            {"oldConnectionId", it->second->wsConnection->getId()},
            {"newConnectionId", connection->getId()}
        });
        
        // 清理旧连接映射
        connectionToUser_.erase(it->second->wsConnection->getId());
    }
    
    // 注册新连接
    auto userConn = std::make_unique<ChatUserConnection>(userId, connection);
    userConnections_[userId] = std::move(userConn);
    connectionToUser_[connection->getId()] = userId;
    
    LOG_INFO_JSON("User connection registered", {
        {"userId", userId},
        {"connectionId", connection->getId()},
        {"totalConnections", userConnections_.size()}
    });
    
    return true;
}

void ChatWebSocketHandler::unregisterUserConnection(const std::string& userId) {
    std::lock_guard<std::mutex> lock(connectionsMutex_);
    
    auto it = userConnections_.find(userId);
    if (it != userConnections_.end()) {
        std::string connectionId = it->second->wsConnection->getId();
        connectionToUser_.erase(connectionId);
        userConnections_.erase(it);
        
        LOG_INFO_JSON("User connection unregistered", {
            {"userId", userId},
            {"connectionId", connectionId},
            {"totalConnections", userConnections_.size()}
        });
    }
}

bool ChatWebSocketHandler::sendMessageToUser(const std::string& targetUserId, const ChatMessage& message) {
    std::lock_guard<std::mutex> lock(connectionsMutex_);
    
    auto it = userConnections_.find(targetUserId);
    if (it == userConnections_.end() || !it->second->isOnline) {
        LOG_WARN_JSON("Target user not online", {
            {"targetUserId", targetUserId},
            {"messageId", message.messageId}
        });
        return false;
    }
    
    nlohmann::json msgJson = message.toJson();
    std::string messageText = msgJson.dump();
    
    bool success = it->second->wsConnection->sendText(messageText);
    
    LOG_INFO_JSON("Message sent to user", {
        {"targetUserId", targetUserId},
        {"messageId", message.messageId},
        {"success", success},
        {"messageSize", messageText.size()}
    });
    
    return success;
}

int ChatWebSocketHandler::broadcastMessage(const std::vector<std::string>& userIds, const ChatMessage& message) {
    int successCount = 0;
    
    for (const auto& userId : userIds) {
        if (sendMessageToUser(userId, message)) {
            successCount++;
        }
    }
    
    LOG_INFO_JSON("Message broadcast completed", {
        {"messageId", message.messageId},
        {"targetUserCount", userIds.size()},
        {"successCount", successCount}
    });
    
    return successCount;
}

std::vector<std::string> ChatWebSocketHandler::getOnlineUsers() const {
    std::lock_guard<std::mutex> lock(connectionsMutex_);
    
    std::vector<std::string> onlineUsers;
    for (const auto& pair : userConnections_) {
        if (pair.second->isOnline) {
            onlineUsers.push_back(pair.first);
        }
    }
    
    return onlineUsers;
}

bool ChatWebSocketHandler::isUserOnline(const std::string& userId) const {
    std::lock_guard<std::mutex> lock(connectionsMutex_);
    
    auto it = userConnections_.find(userId);
    return it != userConnections_.end() && it->second->isOnline;
}

nlohmann::json ChatWebSocketHandler::getConnectionStats() const {
    std::lock_guard<std::mutex> lock(connectionsMutex_);
    
    nlohmann::json stats;
    stats["totalConnections"] = userConnections_.size();
    
    // 直接计算在线用户数，避免调用 getOnlineUsers() 造成死锁
    int onlineUserCount = 0;
    int activeConnections = 0;
    for (const auto& pair : userConnections_) {
        if (pair.second->isOnline) {
            onlineUserCount++;
            activeConnections++;
        }
    }
    stats["onlineUsers"] = onlineUserCount;
    stats["activeConnections"] = activeConnections;
    
    return stats;
}

// 私有方法实现
void ChatWebSocketHandler::onConnectionOpen(std::shared_ptr<net::WebSocketConnection> connection) {
    LOG_INFO_JSON("WebSocket connection opened", {
        {"connectionId", connection->getId()},
        {"action", "connection_open"}
    });
    
    // 发送欢迎消息，等待用户认证
    nlohmann::json welcomeMsg;
    welcomeMsg["type"] = "system";
    welcomeMsg["action"] = "welcome";
    welcomeMsg["message"] = "Connected to chat server. Please authenticate.";
    
    connection->sendText(welcomeMsg.dump());
}

void ChatWebSocketHandler::onMessageReceived(std::shared_ptr<net::WebSocketConnection> connection, 
                                             const net::WebSocketMessage& message) {
    if (message.type != net::WebSocketMessageType::TEXT) {
        LOG_WARN_JSON("Received non-text message, ignoring", {
            {"connectionId", connection->getId()},
            {"messageType", static_cast<int>(message.type)}
        });
        return;
    }
    
    try {
        std::string messageText = message.asText();
        nlohmann::json messageJson = nlohmann::json::parse(messageText);
        
        std::string action = messageJson.value("action", "");
        
        if (action == "auth") {
            handleUserAuth(connection, messageJson);
        } else if (action == "heartbeat") {
            // 获取用户ID
            std::lock_guard<std::mutex> lock(connectionsMutex_);
            auto it = connectionToUser_.find(connection->getId());
            if (it != connectionToUser_.end()) {
                handleHeartbeat(it->second);
            }
        } else if (action == "chat") {
            // 获取发送者ID
            std::lock_guard<std::mutex> lock(connectionsMutex_);
            auto it = connectionToUser_.find(connection->getId());
            if (it != connectionToUser_.end()) {
                handleChatMessage(it->second, messageJson);
            } else {
                LOG_WARN_JSON("Chat message from unauthenticated connection", {
                    {"connectionId", connection->getId()}
                });
            }
        }
        
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to parse WebSocket message", {
            {"connectionId", connection->getId()},
            {"error", e.what()}
        });
    }
}

void ChatWebSocketHandler::onConnectionClose(std::shared_ptr<net::WebSocketConnection> connection, 
                                             net::WebSocketCloseCode closeCode, const std::string& reason) {
    std::string userId;
    
    // 先查找用户ID
    {
        std::lock_guard<std::mutex> lock(connectionsMutex_);
        auto it = connectionToUser_.find(connection->getId());
        if (it != connectionToUser_.end()) {
            userId = it->second;
        }
    }
    
    // 如果找到用户，注销连接（这里会重新获取锁）
    if (!userId.empty()) {
        unregisterUserConnection(userId);
        
        LOG_INFO_JSON("User disconnected", {
            {"userId", userId},
            {"connectionId", connection->getId()},
            {"closeCode", static_cast<int>(closeCode)},
            {"reason", reason}
        });
    } else {
        LOG_INFO_JSON("Unauthenticated connection closed", {
            {"connectionId", connection->getId()},
            {"closeCode", static_cast<int>(closeCode)},
            {"reason", reason}
        });
    }
}

void ChatWebSocketHandler::onConnectionError(std::shared_ptr<net::WebSocketConnection> connection, 
                                             const std::string& error) {
    LOG_ERROR_JSON("WebSocket connection error", {
        {"connectionId", connection->getId()},
        {"error", error}
    });
}

void ChatWebSocketHandler::handleChatMessage(const std::string& senderId, const nlohmann::json& messageJson) {
    try {
        ChatMessage chatMsg = ChatMessage::fromJson(messageJson["message"]);
        chatMsg.senderId = senderId; // 确保发送者ID正确
        
        // 生成消息ID和时间戳
        if (chatMsg.messageId.empty()) {
            // 生成唯一消息ID
            auto now = std::chrono::system_clock::now();
            auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
            chatMsg.messageId = senderId + "_" + std::to_string(timestamp);
        }
        
        if (chatMsg.timestamp.empty()) {
            auto now = std::chrono::system_clock::now();
            auto time_t = std::chrono::system_clock::to_time_t(now);
            std::stringstream ss;
            ss << std::put_time(std::gmtime(&time_t), "%Y-%m-%dT%H:%M:%SZ");
            chatMsg.timestamp = ss.str();
        }
        
        LOG_INFO_JSON("Processing chat message", {
            {"senderId", senderId},
            {"receiverId", chatMsg.receiverId},
            {"messageId", chatMsg.messageId},
            {"messageType", static_cast<int>(chatMsg.type)}
        });
        
        // 检查是否是广播消息（发送到房间/大厅）
        if (chatMsg.receiverId == "broadcast" || chatMsg.receiverId.empty()) {
            // 构建广播消息
            nlohmann::json broadcastMsg;
            broadcastMsg["senderId"] = senderId;
            broadcastMsg["content"] = chatMsg.content;
            broadcastMsg["timestamp"] = chatMsg.timestamp;
            broadcastMsg["messageId"] = chatMsg.messageId;
            broadcastMsg["room"] = messageJson["message"].value("room", "general");
            
            int successCount = 0;
            // 一次性获取锁，避免死锁
            {
                std::lock_guard<std::mutex> lock(connectionsMutex_);
                
                for (const auto& pair : userConnections_) {
                    const std::string& userId = pair.first;
                    const auto& userConn = pair.second;
                    
                    if (userId != senderId && userConn->isOnline) { // 不发送给自己，且用户在线
                        bool sent = userConn->wsConnection->sendText(broadcastMsg.dump());
                        if (sent) successCount++;
                    }
                }
            }
            
            LOG_INFO_JSON("Message broadcast completed", {
                {"senderId", senderId},
                {"messageId", chatMsg.messageId},
                {"targetCount", userConnections_.size() - 1},
                {"successCount", successCount}
            });
            
            // 发送确认给发送者
            nlohmann::json ack;
            ack["type"] = "system";
            ack["action"] = "message_ack";
            ack["messageId"] = chatMsg.messageId;
            ack["delivered"] = successCount > 0;
            
            std::lock_guard<std::mutex> lock(connectionsMutex_);
            auto senderIt = userConnections_.find(senderId);
            if (senderIt != userConnections_.end()) {
                senderIt->second->wsConnection->sendText(ack.dump());
            }
        } else {
            // 点对点消息
            bool sent = sendMessageToUser(chatMsg.receiverId, chatMsg);
            
            // 发送确认给发送者
            nlohmann::json ack;
            ack["type"] = "system";
            ack["action"] = "message_ack";
            ack["messageId"] = chatMsg.messageId;
            ack["delivered"] = sent;
            
            auto senderIt = userConnections_.find(senderId);
            if (senderIt != userConnections_.end()) {
                senderIt->second->wsConnection->sendText(ack.dump());
            }
        }
        
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to handle chat message", {
            {"senderId", senderId},
            {"error", e.what()}
        });
    }
}

void ChatWebSocketHandler::handleHeartbeat(const std::string& userId) {
    std::lock_guard<std::mutex> lock(connectionsMutex_);
    
    auto it = userConnections_.find(userId);
    if (it != userConnections_.end()) {
        it->second->lastHeartbeat = std::chrono::steady_clock::now();
        
        // 发送心跳响应
        nlohmann::json pong;
        pong["type"] = "system";
        pong["action"] = "pong";
        
        it->second->wsConnection->sendText(pong.dump());
    }
}

void ChatWebSocketHandler::handleUserAuth(std::shared_ptr<net::WebSocketConnection> connection, 
                                          const nlohmann::json& authData) {
    std::string userId = authData.value("userId", "");
    std::string token = authData.value("token", "");
    
    if (userId.empty()) {
        LOG_WARN_JSON("Authentication failed: missing userId", {
            {"connectionId", connection->getId()}
        });
        
        nlohmann::json response;
        response["type"] = "system";
        response["action"] = "auth_failed";
        response["message"] = "Missing userId";
        connection->sendText(response.dump());
        return;
    }
    
    // TODO: 验证token的合法性（这里暂时简化，实际应该调用认证服务）
    
    // 注册用户连接
    bool success = registerUserConnection(userId, connection);
    
    nlohmann::json response;
    response["type"] = "system";
    response["action"] = success ? "auth_success" : "auth_failed";
    response["userId"] = userId;
    
    if (success) {
        response["message"] = "Authentication successful";
        LOG_INFO_JSON("User authenticated successfully", {
            {"userId", userId},
            {"connectionId", connection->getId()}
        });
    } else {
        response["message"] = "Authentication failed";
        LOG_WARN_JSON("User authentication failed", {
            {"userId", userId},
            {"connectionId", connection->getId()}
        });
    }
    
    connection->sendText(response.dump());
}

void ChatWebSocketHandler::startHeartbeatChecker() {
    heartbeatRunning_ = true;
    heartbeatThread_ = std::thread([this]() {
        while (heartbeatRunning_) {
            std::this_thread::sleep_for(HEARTBEAT_CHECK_INTERVAL);
            if (heartbeatRunning_) {
                checkHeartbeats();
            }
        }
    });
}

void ChatWebSocketHandler::checkHeartbeats() {
    std::lock_guard<std::mutex> lock(connectionsMutex_);
    
    auto now = std::chrono::steady_clock::now();
    std::vector<std::string> timeoutUsers;
    
    for (auto& pair : userConnections_) {
        auto& userConn = pair.second;
        auto timeSinceLastHeartbeat = now - userConn->lastHeartbeat;
        
        if (timeSinceLastHeartbeat > HEARTBEAT_TIMEOUT) {
            timeoutUsers.push_back(pair.first);
            userConn->isOnline = false;
            
            LOG_WARN_JSON("User connection timeout", {
                {"userId", pair.first},
                {"connectionId", userConn->wsConnection->getId()},
                {"timeoutSeconds", std::chrono::duration_cast<std::chrono::seconds>(timeSinceLastHeartbeat).count()}
            });
        }
    }
    
    // 清理超时连接
    for (const auto& userId : timeoutUsers) {
        unregisterUserConnection(userId);
    }
}

} // namespace chat
