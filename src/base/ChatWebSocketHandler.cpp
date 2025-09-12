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

    const std::string connId = connection->getId();
    auto& perUser = userConnections_[userId];

    // 避免重复注册同一连接
    if (perUser.find(connId) == perUser.end()) {
        perUser[connId] = std::make_unique<ChatUserConnection>(userId, connection);
        connectionToUser_[connId] = userId;
    }

    size_t userConnCount = perUser.size();

    LOG_INFO_JSON("User connection registered", {
        {"userId", userId},
        {"connectionId", connId},
        {"userConnectionCount", userConnCount}
    });

    return true;
}

void ChatWebSocketHandler::unregisterUserConnection(const std::string& userId) {
    std::lock_guard<std::mutex> lock(connectionsMutex_);

    auto it = userConnections_.find(userId);
    if (it != userConnections_.end()) {
        // 清理该用户的所有连接
        for (const auto& kv : it->second) {
            connectionToUser_.erase(kv.first);
        }
        userConnections_.erase(it);

        LOG_INFO_JSON("All user connections unregistered", {
            {"userId", userId}
        });
    }
}

void ChatWebSocketHandler::unregisterConnection(const std::string& connectionId) {
    std::lock_guard<std::mutex> lock(connectionsMutex_);

    auto cui = connectionToUser_.find(connectionId);
    if (cui != connectionToUser_.end()) {
        const std::string userId = cui->second;
        connectionToUser_.erase(cui);

        auto uit = userConnections_.find(userId);
        if (uit != userConnections_.end()) {
            uit->second.erase(connectionId);
            if (uit->second.empty()) {
                userConnections_.erase(uit);
            }
        }

        LOG_INFO_JSON("Single connection unregistered", {
            {"userId", userId},
            {"connectionId", connectionId}
        });
    }
}

bool ChatWebSocketHandler::sendMessageToUser(const std::string& targetUserId, const ChatMessage& message) {
    std::lock_guard<std::mutex> lock(connectionsMutex_);

    auto it = userConnections_.find(targetUserId);
    if (it == userConnections_.end() || it->second.empty()) {
        LOG_WARN_JSON("Target user not online", {
            {"targetUserId", targetUserId},
            {"messageId", message.messageId}
        });
        return false;
    }

    nlohmann::json msgJson = message.toJson();
    std::string messageText = msgJson.dump();

    int sentCount = 0;
    for (const auto& kv : it->second) {
        const auto& userConn = kv.second;
        if (userConn->isOnline && userConn->wsConnection) {
            if (userConn->wsConnection->sendText(messageText)) {
                ++sentCount;
            }
        }
    }

    LOG_INFO_JSON("Message sent to user (multi-connection)", {
        {"targetUserId", targetUserId},
        {"messageId", message.messageId},
        {"sentConnections", sentCount},
        {"messageSize", messageText.size()}
    });

    return sentCount > 0;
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
        const auto& conns = pair.second;
        bool anyOnline = false;
        for (const auto& ck : conns) {
            if (ck.second && ck.second->isOnline) { anyOnline = true; break; }
        }
        if (anyOnline) {
            onlineUsers.push_back(pair.first);
        }
    }

    return onlineUsers;
}

bool ChatWebSocketHandler::isUserOnline(const std::string& userId) const {
    std::lock_guard<std::mutex> lock(connectionsMutex_);

    auto it = userConnections_.find(userId);
    if (it == userConnections_.end()) return false;
    for (const auto& ck : it->second) {
        if (ck.second && ck.second->isOnline) return true;
    }
    return false;
}

nlohmann::json ChatWebSocketHandler::getConnectionStats() const {
    std::lock_guard<std::mutex> lock(connectionsMutex_);
    
    nlohmann::json stats;
    size_t totalConnections = 0;
    int onlineUserCount = 0;
    int activeConnections = 0;

    for (const auto& pair : userConnections_) {
        const auto& conns = pair.second;
        totalConnections += conns.size();
        bool anyOnline = false;
        for (const auto& ck : conns) {
            if (ck.second && ck.second->isOnline) { anyOnline = true; ++activeConnections; }
        }
        if (anyOnline) ++onlineUserCount;
    }

    stats["totalConnections"] = totalConnections;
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
        
        // 详细的消息接收日志
        LOG_INFO_JSON("WebSocket message received", {
            {"connectionId", connection->getId()},
            {"messageLength", messageText.length()},
            {"messageText", messageText}
        });
        
        nlohmann::json messageJson = nlohmann::json::parse(messageText);
        
        std::string action = messageJson.value("action", "");
        
        LOG_INFO_JSON("Processing WebSocket action", {
            {"connectionId", connection->getId()},
            {"action", action}
        });
        
        if (action == "auth") {
            LOG_INFO_JSON("Authentication request received", {
                {"connectionId", connection->getId()}
            });
            handleUserAuth(connection, messageJson);
        } else if (action == "heartbeat") {
            // 获取用户ID
            std::lock_guard<std::mutex> lock(connectionsMutex_);
            auto it = connectionToUser_.find(connection->getId());
            if (it != connectionToUser_.end()) {
                handleHeartbeat(it->second, connection->getId());
            }
        } else if (action == "chat") {
            LOG_INFO_JSON("Chat message received", {
                {"connectionId", connection->getId()}
            });
            // 获取发送者ID
            std::lock_guard<std::mutex> lock(connectionsMutex_);
            auto it = connectionToUser_.find(connection->getId());
            if (it != connectionToUser_.end()) {
                LOG_INFO_JSON("Processing chat message from authenticated user", {
                    {"connectionId", connection->getId()},
                    {"userId", it->second}
                });
                handleChatMessage(it->second, connection->getId(), messageJson);
            } else {
                LOG_WARN_JSON("Chat message from unauthenticated connection", {
                    {"connectionId", connection->getId()},
                    {"totalAuthenticatedUsers", connectionToUser_.size()}
                });
            }
        } else if (action == "get_online_users") {
            std::vector<std::string> users = getOnlineUsers();
            nlohmann::json resp = {
                {"type", "system"},
                {"action", "online_users"},
                {"users", users}
            };
            connection->sendText(resp.dump());
        } else {
            LOG_WARN_JSON("Unknown action received", {
                {"connectionId", connection->getId()},
                {"action", action}
            });
        }
        
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to parse WebSocket message", {
            {"connectionId", connection->getId()},
            {"error", e.what()},
            {"messageText", message.asText()}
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
    
    // 如果找到用户，注销该连接（精准清理）
    if (!userId.empty()) {
        unregisterConnection(connection->getId());
        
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

void ChatWebSocketHandler::handleChatMessage(const std::string& senderId,
                                             const std::string& senderConnectionId,
                                             const nlohmann::json& messageJson) {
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
            int totalOnlineUsers = 0;
            
            // 一次性获取锁，避免死锁
            {
                std::lock_guard<std::mutex> lock(connectionsMutex_);

                LOG_INFO_JSON("Broadcasting message to all users", {
                    {"senderId", senderId},
                    {"totalUsers", userConnections_.size()},
                    {"messageContent", chatMsg.content}
                });

                for (const auto& pair : userConnections_) {
                    const std::string& userId = pair.first;
                    const auto& conns = pair.second;

                    bool anyOnline = false;
                    for (const auto& ck : conns) {
                        const auto& uconn = ck.second;
                        if (!uconn || !uconn->isOnline || !uconn->wsConnection) continue;
                        anyOnline = true;
                        bool sent = uconn->wsConnection->sendText(broadcastMsg.dump());
                        if (sent) {
                            successCount++;
                            LOG_DEBUG_JSON("Message sent to connection", {
                                {"targetUserId", userId},
                                {"connectionId", ck.first}
                            });
                        } else {
                            LOG_WARN_JSON("Failed to send message to connection", {
                                {"targetUserId", userId},
                                {"connectionId", ck.first}
                            });
                        }
                    }
                    if (anyOnline) ++totalOnlineUsers;
                }
            }
            
            LOG_INFO_JSON("Message broadcast completed", {
                {"senderId", senderId},
                {"messageId", chatMsg.messageId},
                {"totalOnlineUsers", totalOnlineUsers},
                {"successCount", successCount}
            });
            
            // 发送确认给发送者
            nlohmann::json ack;
            ack["type"] = "system";
            ack["action"] = "message_ack";
            ack["messageId"] = chatMsg.messageId;
            ack["delivered"] = successCount > 0;
            
            {
                std::lock_guard<std::mutex> lock(connectionsMutex_);
                auto cui = connectionToUser_.find(senderConnectionId);
                if (cui != connectionToUser_.end()) {
                    // 直接给该连接回执
                    auto userIt = userConnections_.find(senderId);
                    if (userIt != userConnections_.end()) {
                        auto connIt = userIt->second.find(senderConnectionId);
                        if (connIt != userIt->second.end() && connIt->second && connIt->second->wsConnection) {
                            connIt->second->wsConnection->sendText(ack.dump());
                        }
                    }
                }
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
            {
                std::lock_guard<std::mutex> lock(connectionsMutex_);
                auto userIt = userConnections_.find(senderId);
                if (userIt != userConnections_.end()) {
                    auto connIt = userIt->second.find(senderConnectionId);
                    if (connIt != userIt->second.end() && connIt->second && connIt->second->wsConnection) {
                        connIt->second->wsConnection->sendText(ack.dump());
                    }
                }
            }
        }
        
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to handle chat message", {
            {"senderId", senderId},
            {"error", e.what()}
        });
    }
}

void ChatWebSocketHandler::handleHeartbeat(const std::string& userId, const std::string& connectionId) {
    std::lock_guard<std::mutex> lock(connectionsMutex_);

    auto uit = userConnections_.find(userId);
    if (uit != userConnections_.end()) {
        auto cit = uit->second.find(connectionId);
        if (cit != uit->second.end() && cit->second) {
            cit->second->lastHeartbeat = std::chrono::steady_clock::now();

            nlohmann::json pong;
            pong["type"] = "system";
            pong["action"] = "pong";
            if (cit->second->wsConnection) {
                cit->second->wsConnection->sendText(pong.dump());
            }
        }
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
    std::vector<std::pair<std::string, std::string>> timeoutConnections; // {userId, connectionId}

    {
        std::lock_guard<std::mutex> lock(connectionsMutex_);

        auto now = std::chrono::steady_clock::now();
        for (auto& upair : userConnections_) {
            const std::string& userId = upair.first;
            auto& conns = upair.second;
            for (const auto& ck : conns) {
                const std::string& connId = ck.first;
                const auto& uconn = ck.second;
                if (!uconn) continue;
                auto timeSinceLastHeartbeat = now - uconn->lastHeartbeat;
                if (timeSinceLastHeartbeat > HEARTBEAT_TIMEOUT) {
                    // 标记为离线，稍后统一清理
                    timeoutConnections.emplace_back(userId, connId);
                    LOG_WARN_JSON("User connection timeout", {
                        {"userId", userId},
                        {"connectionId", connId},
                        {"timeoutSeconds", std::chrono::duration_cast<std::chrono::seconds>(timeSinceLastHeartbeat).count()}
                    });
                }
            }
        }
    }

    // 分离锁后再清理，避免死锁
    for (const auto& p : timeoutConnections) {
        unregisterConnection(p.second);
    }
}

} // namespace chat
