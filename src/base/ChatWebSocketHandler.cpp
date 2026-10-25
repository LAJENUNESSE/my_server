#include "ChatWebSocketHandler.h"
#include "StructuredLogger.h"
#include "TraceContext.h"
#include "SecurityService.h"
#include <sstream>
#include <iomanip>
#include <chrono>
#include <random>
#include <tuple>
#include <algorithm>
#include <unordered_set>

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
                                                  std::shared_ptr<net::WebSocketConnection> connection,
                                                  const std::string& displayName) {
    std::lock_guard<std::mutex> lock(connectionsMutex_);

    const std::string connId = connection->getId();
    auto& perUser = userConnections_[userId];
    const std::string resolvedDisplayName = displayName.empty() ? userId : displayName;

    // 避免重复注册同一连接
    auto existing = perUser.find(connId);
    if (existing == perUser.end()) {
        perUser[connId] = std::make_unique<ChatUserConnection>(userId, connection, resolvedDisplayName);
    } else if (existing->second) {
        existing->second->wsConnection = connection;
        existing->second->displayName = resolvedDisplayName;
        existing->second->isOnline = true;
        existing->second->lastHeartbeat = std::chrono::steady_clock::now();
    } else {
        perUser[connId] = std::make_unique<ChatUserConnection>(userId, connection, resolvedDisplayName);
    }
    connectionToUser_[connId] = userId;
    if (connectionRooms_.find(connId) == connectionRooms_.end()) {
        connectionRooms_[connId] = "general";
    }

    size_t userConnCount = perUser.size();

    LOG_INFO_JSON("User connection registered", {
        {"userId", userId},
        {"connectionId", connId},
        {"displayName", resolvedDisplayName},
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
            // 修复资源泄漏：同时清理 connectionRooms_
            connectionRooms_.erase(kv.first);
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
    connectionRooms_.erase(connectionId);
}

bool ChatWebSocketHandler::sendMessageToUser(const std::string& targetUserId, const ChatMessage& message) {
    std::string senderName = message.senderId;
    std::string room = "general";
    if (message.metadata.is_object()) {
        auto nameIt = message.metadata.find("senderName");
        if (nameIt != message.metadata.end() && nameIt->is_string()) {
            senderName = nameIt->get<std::string>();
        }
        auto roomIt = message.metadata.find("room");
        if (roomIt != message.metadata.end() && roomIt->is_string()) {
            room = roomIt->get<std::string>();
        }
    }

    nlohmann::json msgJson;
    msgJson["type"] = "message";
    msgJson["senderId"] = message.senderId;
    msgJson["sender"] = senderName;
    msgJson["receiverId"] = targetUserId;
    msgJson["content"] = message.content;
    msgJson["timestamp"] = message.timestamp;
    msgJson["messageId"] = message.messageId;
    msgJson["room"] = room;
    if (!message.conversationId.empty()) {
        msgJson["conversationId"] = message.conversationId;
    }
    if (message.metadata.is_object() && !message.metadata.empty()) {
        msgJson["metadata"] = message.metadata;
    }

    const std::string messageText = msgJson.dump();

    // 锁内只收集目标连接，网络 I/O 在锁外执行，避免阻塞其他连接的注册/查询
    std::vector<std::shared_ptr<net::WebSocketConnection>> targets;
    {
        std::lock_guard<std::mutex> lock(connectionsMutex_);

        auto it = userConnections_.find(targetUserId);
        if (it == userConnections_.end() || it->second.empty()) {
            LOG_WARN_JSON("Target user not online", {
                {"targetUserId", targetUserId},
                {"messageId", message.messageId}
            });
            return false;
        }

        for (const auto& kv : it->second) {
            const auto& userConn = kv.second;
            if (userConn->isOnline && userConn->wsConnection) {
                targets.push_back(userConn->wsConnection);
            }
        }
    }

    int sentCount = 0;
    for (const auto& wsConn : targets) {
        if (wsConn->sendText(messageText)) {
            ++sentCount;
        }
    }

    LOG_INFO_JSON("Message sent to user (multi-connection)", {
        {"targetUserId", targetUserId},
        {"messageId", message.messageId},
        {"sentConnections", sentCount},
        {"messageSize", messageText.size()},
        {"room", room}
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

    if (!connection->sendText(welcomeMsg.dump())) {
      LOG_WARN_JSON("Failed to send welcome message", {
          {"connectionId", connection->getId()}
      });
    }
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
        if (action.empty()) {
            std::string type = messageJson.value("type", "");
            if (type == "message") {
                action = "chat";
            } else {
                action = type;
            }
        }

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
            // 复制 userId 后立即释放锁，handleHeartbeat 内部会重新加锁（非递归锁，重复加锁会死锁）
            std::string userId;
            {
                std::lock_guard<std::mutex> lock(connectionsMutex_);
                auto it = connectionToUser_.find(connection->getId());
                if (it != connectionToUser_.end()) {
                    userId = it->second;
                }
            }
            if (!userId.empty()) {
                handleHeartbeat(userId, connection->getId());
            }
        } else if (action == "chat") {
            LOG_INFO_JSON("Chat message received", {
                {"connectionId", connection->getId()}
            });
            // 获取发送者ID - 修复竞态条件：复制数据后释放锁
            std::string senderId;
            {
                std::lock_guard<std::mutex> lock(connectionsMutex_);
                auto it = connectionToUser_.find(connection->getId());
                if (it != connectionToUser_.end()) {
                    senderId = it->second;  // 复制数据
                }
            }
            
            if (!senderId.empty()) {
                LOG_INFO_JSON("Processing chat message from authenticated user", {
                    {"connectionId", connection->getId()},
                    {"userId", senderId}
                });
                // 在锁外调用处理函数，避免死锁和长时间持有锁
                handleChatMessage(senderId, connection->getId(), messageJson);
            } else {
                std::size_t totalAuthenticated;
                {
                    std::lock_guard<std::mutex> lock(connectionsMutex_);
                    totalAuthenticated = connectionToUser_.size();
                }
                LOG_WARN_JSON("Chat message from unauthenticated connection", {
                    {"connectionId", connection->getId()},
                    {"totalAuthenticatedUsers", totalAuthenticated}
                });
            }
        } else if (action == "join_room") {
            std::string room = messageJson.value("room", "general");
            if (room.empty()) {
                room = "general";
            }
            {
                std::lock_guard<std::mutex> lock(connectionsMutex_);
                connectionRooms_[connection->getId()] = room;
            }

            nlohmann::json response = {
                {"type", "system"},
                {"action", "room_joined"},
                {"room", room}
            };
            connection->sendText(response.dump());
            LOG_INFO_JSON("Connection joined room", {
                {"connectionId", connection->getId()},
                {"room", room}
            });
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
    std::string displayName;
    
    // 先查找用户ID
    {
        std::lock_guard<std::mutex> lock(connectionsMutex_);
        auto it = connectionToUser_.find(connection->getId());
        if (it != connectionToUser_.end()) {
            userId = it->second;
            auto uit = userConnections_.find(userId);
            if (uit != userConnections_.end()) {
                auto cit = uit->second.find(connection->getId());
                if (cit != uit->second.end() && cit->second) {
                    displayName = cit->second->displayName;
                }
            }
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

        notifyUserStatusChange(userId, displayName.empty() ? userId : displayName, false);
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
        const bool hasWrappedMessage = messageJson.contains("message") && messageJson["message"].is_object();
        nlohmann::json normalizedMessage = hasWrappedMessage ? messageJson["message"] : messageJson;

        if (normalizedMessage.contains("type") && !normalizedMessage["type"].is_number_integer()) {
            normalizedMessage.erase("type");
        }

        auto tsIt = normalizedMessage.find("timestamp");
        if (tsIt != normalizedMessage.end()) {
            if (tsIt->is_number_unsigned()) {
                normalizedMessage["timestamp"] = std::to_string(tsIt->get<unsigned long long>());
            } else if (tsIt->is_number_integer()) {
                normalizedMessage["timestamp"] = std::to_string(tsIt->get<long long>());
            } else if (tsIt->is_number_float()) {
                normalizedMessage["timestamp"] = std::to_string(tsIt->get<double>());
            } else if (!tsIt->is_string()) {
                normalizedMessage.erase("timestamp");
            }
        }

        ChatMessage chatMsg = ChatMessage::fromJson(normalizedMessage);
        chatMsg.senderId = senderId;

        if (!chatMsg.metadata.is_object()) {
            chatMsg.metadata = nlohmann::json::object();
        }

        if (chatMsg.content.empty()) {
            if (normalizedMessage.contains("content") && normalizedMessage["content"].is_string()) {
                chatMsg.content = normalizedMessage["content"].get<std::string>();
            } else if (messageJson.contains("content") && messageJson["content"].is_string()) {
                chatMsg.content = messageJson["content"].get<std::string>();
            }
        }

        if (chatMsg.receiverId.empty() && normalizedMessage.contains("receiverId") && normalizedMessage["receiverId"].is_string()) {
            chatMsg.receiverId = normalizedMessage["receiverId"].get<std::string>();
        }

        std::string room = "general";
        if (normalizedMessage.contains("room") && normalizedMessage["room"].is_string()) {
            room = normalizedMessage["room"].get<std::string>();
        } else if (messageJson.contains("room") && messageJson["room"].is_string()) {
            room = messageJson["room"].get<std::string>();
        } else {
            std::lock_guard<std::mutex> lock(connectionsMutex_);
            auto roomIt = connectionRooms_.find(senderConnectionId);
            if (roomIt != connectionRooms_.end()) {
                room = roomIt->second;
            }
        }
        if (room.empty()) {
            room = "general";
        }
        chatMsg.metadata["room"] = room;
        if (chatMsg.conversationId.empty()) {
            chatMsg.conversationId = room;
        }

        auto resolveDisplayName = [this](const std::string& uid, const std::string& connId) -> std::string {
            std::lock_guard<std::mutex> lock(connectionsMutex_);
            auto userIt = userConnections_.find(uid);
            if (userIt != userConnections_.end()) {
                if (!connId.empty()) {
                    auto connIt = userIt->second.find(connId);
                    if (connIt != userIt->second.end() && connIt->second && !connIt->second->displayName.empty()) {
                        return connIt->second->displayName;
                    }
                }
                for (const auto& entry : userIt->second) {
                    if (entry.second && !entry.second->displayName.empty()) {
                        return entry.second->displayName;
                    }
                }
            }
            return uid;
        };

        std::string senderDisplayName = resolveDisplayName(senderId, senderConnectionId);
        chatMsg.metadata["senderName"] = senderDisplayName;

        if (chatMsg.messageId.empty()) {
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
            {"senderDisplayName", senderDisplayName},
            {"receiverId", chatMsg.receiverId},
            {"messageId", chatMsg.messageId},
            {"messageType", static_cast<int>(chatMsg.type)},
            {"room", room}
        });

        if (chatMsg.receiverId == "broadcast" || chatMsg.receiverId.empty()) {
            nlohmann::json broadcastMsg;
            broadcastMsg["type"] = "message";
            broadcastMsg["senderId"] = senderId;
            broadcastMsg["sender"] = senderDisplayName;
            broadcastMsg["content"] = chatMsg.content;
            broadcastMsg["timestamp"] = chatMsg.timestamp;
            broadcastMsg["messageId"] = chatMsg.messageId;
            broadcastMsg["room"] = room;
            broadcastMsg["receiverId"] = "broadcast";
            if (!chatMsg.conversationId.empty()) {
                broadcastMsg["conversationId"] = chatMsg.conversationId;
            }
            if (chatMsg.metadata.is_object() && !chatMsg.metadata.empty()) {
                broadcastMsg["metadata"] = chatMsg.metadata;
            }

            const std::string broadcastPayload = broadcastMsg.dump();

            int successCount = 0;
            int totalOnlineUsers = 0;
            std::vector<std::pair<std::string, std::shared_ptr<net::WebSocketConnection>>> recipients;

            {
                std::lock_guard<std::mutex> lock(connectionsMutex_);

                LOG_INFO_JSON("Broadcasting message to all users", {
                    {"senderId", senderId},
                    {"room", room},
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
                        recipients.emplace_back(userId, uconn->wsConnection);
                    }
                    if (anyOnline) ++totalOnlineUsers;
                }
            }

            // 在锁外发送消息，避免阻塞其他线程
            for (const auto& [userId, wsConn] : recipients) {
                bool sent = wsConn->sendText(broadcastPayload);
                if (sent) {
                    successCount++;
                    LOG_DEBUG_JSON("Message sent to connection", {
                        {"targetUserId", userId}
                    });
                } else {
                    LOG_WARN_JSON("Failed to send message to connection", {
                        {"targetUserId", userId}
                    });
                }
            }

            LOG_INFO_JSON("Message broadcast completed", {
                {"senderId", senderId},
                {"messageId", chatMsg.messageId},
                {"totalOnlineUsers", totalOnlineUsers},
                {"successCount", successCount},
                {"room", room}
            });

            nlohmann::json ack;
            ack["type"] = "system";
            ack["action"] = "message_ack";
            ack["messageId"] = chatMsg.messageId;
            ack["delivered"] = successCount > 0;
            ack["room"] = room;

            // 修复 Use-After-Free：在锁内复制 shared_ptr，然后在锁外使用
            std::shared_ptr<net::WebSocketConnection> senderConn;
            {
                std::lock_guard<std::mutex> lock(connectionsMutex_);
                auto cui = connectionToUser_.find(senderConnectionId);
                if (cui != connectionToUser_.end()) {
                    auto userIt = userConnections_.find(cui->second);
                    if (userIt != userConnections_.end()) {
                        auto connIt = userIt->second.find(senderConnectionId);
                        if (connIt != userIt->second.end() && connIt->second) {
                            senderConn = connIt->second->wsConnection;  // 复制 shared_ptr
                        }
                    }
                }
            }
            // 在锁外发送，避免长时间持有锁，同时保证连接有效性
            if (senderConn) {
                senderConn->sendText(ack.dump());
            }
        } else {
            bool sent = sendMessageToUser(chatMsg.receiverId, chatMsg);

            nlohmann::json ack;
            ack["type"] = "system";
            ack["action"] = "message_ack";
            ack["messageId"] = chatMsg.messageId;
            ack["delivered"] = sent;
            ack["room"] = room;
            
            // 修复 Use-After-Free：在锁内复制 shared_ptr，然后在锁外使用
            std::shared_ptr<net::WebSocketConnection> senderConn;
            {
                std::lock_guard<std::mutex> lock(connectionsMutex_);
                auto cui = connectionToUser_.find(senderConnectionId);
                if (cui != connectionToUser_.end()) {
                    auto userIt = userConnections_.find(cui->second);
                    if (userIt != userConnections_.end()) {
                        auto connIt = userIt->second.find(senderConnectionId);
                        if (connIt != userIt->second.end() && connIt->second) {
                            senderConn = connIt->second->wsConnection;  // 复制 shared_ptr
                        }
                    }
                }
            }
            // 在锁外发送，避免长时间持有锁，同时保证连接有效性
            if (senderConn) {
                senderConn->sendText(ack.dump());
            }
        }

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to handle chat message", {
            {"senderId", senderId},
            {"error", e.what()}
        });
    }
}

void ChatWebSocketHandler::notifyUserStatusChange(const std::string& userId,
                                                  const std::string& displayName,
                                                  bool joined) {
    std::vector<std::shared_ptr<net::WebSocketConnection>> recipients;
    {
        std::lock_guard<std::mutex> lock(connectionsMutex_);

        if (!joined) {
            auto uit = userConnections_.find(userId);
            if (uit != userConnections_.end()) {
                bool anyOnline = false;
                for (const auto& entry : uit->second) {
                    if (entry.second && entry.second->isOnline) {
                        anyOnline = true;
                        break;
                    }
                }
                if (anyOnline) {
                    return;
                }
            }
        }

        for (const auto& pair : userConnections_) {
            for (const auto& ck : pair.second) {
                const auto& uconn = ck.second;
                if (!uconn || !uconn->isOnline || !uconn->wsConnection) {
                    continue;
                }
                if (pair.first == userId) {
                    continue;
                }
                recipients.push_back(uconn->wsConnection);
            }
        }
    }

    if (recipients.empty()) {
        return;
    }

    const std::string resolvedName = displayName.empty() ? userId : displayName;
    nlohmann::json payload = {
        {"type", joined ? "user_joined" : "user_left"},
        {"username", resolvedName},
        {"userId", userId}
    };
    const std::string text = payload.dump();

    for (auto& conn : recipients) {
        if (conn) {
            conn->sendText(text);
        }
    }
}

void ChatWebSocketHandler::sendOnlineUsersSnapshot(std::shared_ptr<net::WebSocketConnection> connection) {
    if (!connection) {
        LOG_WARN_JSON("Cannot send online users snapshot: connection is null", {});
        return;
    }
    auto names = collectOnlineDisplayNames();
    nlohmann::json snapshot = {
        {"type", "online_users"},
        {"users", names}
    };
    if (!connection->sendText(snapshot.dump())) {
      LOG_WARN_JSON("Failed to send online users snapshot", {
          {"connectionId", connection->getId()}
      });
    }
}

std::vector<std::string> ChatWebSocketHandler::collectOnlineDisplayNames() const {
    std::unordered_set<std::string> seen;
    std::vector<std::string> names;

    std::lock_guard<std::mutex> lock(connectionsMutex_);
    for (const auto& pair : userConnections_) {
        for (const auto& ck : pair.second) {
            const auto& uconn = ck.second;
            if (!uconn || !uconn->isOnline) {
                continue;
            }
            std::string resolved = uconn->displayName.empty() ? pair.first : uconn->displayName;
            if (seen.insert(resolved).second) {
                names.push_back(resolved);
            }
            break;
        }
    }

    std::sort(names.begin(), names.end());
    return names;
}

void ChatWebSocketHandler::handleHeartbeat(const std::string& userId, const std::string& connectionId) {
    std::shared_ptr<net::WebSocketConnection> wsConn;
    {
        std::lock_guard<std::mutex> lock(connectionsMutex_);

        auto uit = userConnections_.find(userId);
        if (uit != userConnections_.end()) {
            auto cit = uit->second.find(connectionId);
            if (cit != uit->second.end() && cit->second) {
                cit->second->lastHeartbeat = std::chrono::steady_clock::now();
                wsConn = cit->second->wsConnection;
            }
        }
    }

    // pong 发送在锁外进行，避免网络 I/O 阻塞连接表
    if (wsConn) {
        nlohmann::json pong;
        pong["type"] = "system";
        pong["action"] = "pong";
        wsConn->sendText(pong.dump());
    }
}

void ChatWebSocketHandler::setSecurityService(std::shared_ptr<base::SecurityService> securityService) {
    securityService_ = std::move(securityService);
}

void ChatWebSocketHandler::handleUserAuth(std::shared_ptr<net::WebSocketConnection> connection,
                                          const nlohmann::json& authData) {
    std::string userId = authData.value("userId", "");
    std::string displayName = authData.value("displayName", "");
    std::string token = authData.value("token", "");
    if (displayName.empty()) {
        displayName = authData.value("username", "");
    }
    
    if (authData.contains("user") && authData["user"].is_object()) {
        const auto& userObj = authData["user"];
        if (userId.empty() && userObj.contains("id")) {
            const auto& idNode = userObj["id"];
            if (idNode.is_string()) {
                userId = idNode.get<std::string>();
            } else if (idNode.is_number_unsigned()) {
                userId = std::to_string(idNode.get<unsigned long long>());
            } else if (idNode.is_number_integer()) {
                userId = std::to_string(idNode.get<long long>());
            }
        }
        if (displayName.empty()) {
            if (userObj.contains("username") && userObj["username"].is_string()) {
                displayName = userObj["username"].get<std::string>();
            } else if (userObj.contains("name") && userObj["name"].is_string()) {
                displayName = userObj["name"].get<std::string>();
            }
        }
        if (userId.empty() && userObj.contains("username") && userObj["username"].is_string()) {
            userId = userObj["username"].get<std::string>();
        }
    }
    
    if (userId.empty() && !displayName.empty()) {
        userId = displayName;
    }
    if (displayName.empty()) {
        displayName = userId;
    }
    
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
    
    // 验证 token 合法性：配置了 SecurityService 时以 token 中的身份为准，
    // 防止客户端伪造 userId 冒充他人
    if (securityService_) {
        if (token.empty()) {
            LOG_WARN_JSON("Authentication rejected: token required", {
                {"connectionId", connection->getId()}
            });
            nlohmann::json response;
            response["type"] = "system";
            response["action"] = "auth_failed";
            response["message"] = "Token required";
            connection->sendText(response.dump());
            return;
        }

        auto [authResult, session] = securityService_->validateToken(token);
        if (authResult != base::SecurityService::AuthResult::Success || !session) {
            LOG_WARN_JSON("Authentication rejected: invalid token", {
                {"connectionId", connection->getId()},
                {"claimedUserId", userId}
            });
            nlohmann::json response;
            response["type"] = "system";
            response["action"] = "auth_failed";
            response["message"] = "Invalid or expired token";
            connection->sendText(response.dump());
            return;
        }

        // 以 token 声明的身份为准，客户端上报的 userId 仅作参考
        userId = session->userId;
        if (displayName.empty()) {
            displayName = session->username;
        }
    } else {
        LOG_WARN_JSON("Auth accepted without token validation: SecurityService not configured", {
            {"connectionId", connection->getId()},
            {"userId", userId}
        });
    }
    
    // 注册用户连接
    bool success = registerUserConnection(userId, connection, displayName);
    
    nlohmann::json response;
    response["type"] = "system";
    response["action"] = success ? "auth_success" : "auth_failed";
    response["userId"] = userId;
    response["displayName"] = displayName;
    
    if (success) {
        response["message"] = "Authentication successful";
        LOG_INFO_JSON("User authenticated successfully", {
            {"userId", userId},
            {"connectionId", connection->getId()},
            {"displayName", displayName}
        });
    } else {
        response["message"] = "Authentication failed";
        LOG_WARN_JSON("User authentication failed", {
            {"userId", userId},
            {"connectionId", connection->getId()},
            {"displayName", displayName}
        });
    }
    
    connection->sendText(response.dump());
    
    if (success) {
        sendOnlineUsersSnapshot(connection);
        notifyUserStatusChange(userId, displayName.empty() ? userId : displayName, true);
    }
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
    std::vector<std::tuple<std::string, std::string, std::string>> timeoutConnections; // {userId, connectionId, displayName}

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
                    timeoutConnections.emplace_back(userId, connId, uconn->displayName);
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
        unregisterConnection(std::get<1>(p));
        notifyUserStatusChange(std::get<0>(p),
                               std::get<2>(p).empty() ? std::get<0>(p) : std::get<2>(p),
                               false);
    }
}

} // namespace chat
