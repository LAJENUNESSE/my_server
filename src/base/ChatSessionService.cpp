#include "ChatSessionService.h"
#include "TraceContext.h"
#include <sstream>
#include <iomanip>
#include <chrono>
#include <algorithm>

namespace chat {

// SessionInfo JSON序列化实现
nlohmann::json SessionInfo::toJson() const {
    nlohmann::json json;
    json["sessionId"] = sessionId;
    json["type"] = static_cast<int>(type);
    json["participantId"] = participantId;
    json["participantName"] = participantName;
    json["participantAvatar"] = participantAvatar;
    json["lastMessageId"] = lastMessageId;
    json["lastMessageContent"] = lastMessageContent;
    json["lastMessageSender"] = lastMessageSender;
    
    // 时间转换为ISO 8601格式
    auto time_t = std::chrono::system_clock::to_time_t(lastMessageTime);
    std::stringstream ss;
    ss << std::put_time(std::gmtime(&time_t), "%Y-%m-%dT%H:%M:%SZ");
    json["lastMessageTime"] = ss.str();
    
    auto active_time_t = std::chrono::system_clock::to_time_t(lastActiveTime);
    std::stringstream ss2;
    ss2 << std::put_time(std::gmtime(&active_time_t), "%Y-%m-%dT%H:%M:%SZ");
    json["lastActiveTime"] = ss2.str();
    
    json["status"] = static_cast<int>(status);
    json["unreadCount"] = unreadCount;
    json["isPinned"] = isPinned;
    json["metadata"] = metadata;
    
    return json;
}

SessionInfo SessionInfo::fromJson(const nlohmann::json& json) {
    SessionInfo info;
    info.sessionId = json.value("sessionId", "");
    info.type = static_cast<SessionType>(json.value("type", 0));
    info.participantId = json.value("participantId", "");
    info.participantName = json.value("participantName", "");
    info.participantAvatar = json.value("participantAvatar", "");
    info.lastMessageId = json.value("lastMessageId", "");
    info.lastMessageContent = json.value("lastMessageContent", "");
    info.lastMessageSender = json.value("lastMessageSender", "");
    info.status = static_cast<SessionStatus>(json.value("status", 0));
    info.unreadCount = json.value("unreadCount", 0);
    info.isPinned = json.value("isPinned", false);
    info.metadata = json.value("metadata", nlohmann::json::object());
    
    // 解析时间字符串（简化实现）
    info.lastMessageTime = std::chrono::system_clock::now();
    info.lastActiveTime = std::chrono::system_clock::now();
    
    return info;
}

// ChatSessionService实现
ChatSessionService::ChatSessionService(std::shared_ptr<base::IDatabaseService> dbService,
                                     std::shared_ptr<ChatWebSocketHandler> wsHandler)
    : databaseService_(dbService)
    , webSocketHandler_(wsHandler)
    , initialized_(false)
    , lastCacheUpdate_(std::chrono::steady_clock::now())
    , totalSessions_(0)
    , activeSessions_(0)
    , totalMessages_(0) {
}

ChatSessionService::~ChatSessionService() = default;

bool ChatSessionService::initialize() {
    if (initialized_) {
        return true;
    }

    LOG_INFO_JSON("Initializing ChatSessionService", {
        {"action", "initialize"},
        {"component", "ChatSessionService"}
    });

    try {
        // 创建会话相关表
        if (!createSessionTables()) {
            LOG_ERROR_JSON("Failed to create session tables", {
                {"component", "ChatSessionService"}
            });
            return false;
        }

        initialized_ = true;
        
        LOG_INFO_JSON("ChatSessionService initialized successfully", {
            {"component", "ChatSessionService"},
            {"status", "initialized"}
        });

        return true;

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Exception during ChatSessionService initialization", {
            {"component", "ChatSessionService"},
            {"error", e.what()}
        });
        return false;
    }
}

std::vector<SessionInfo> ChatSessionService::getUserSessions(const std::string& userId, 
                                                           int limit, int offset) {
    base::TraceGuard guard(base::TraceIdGenerator::generateTraceId());
    
    std::vector<SessionInfo> sessions;
    
    if (userId.empty() || limit <= 0) {
        return sessions;
    }

    try {
        // 检查缓存
        {
            std::lock_guard<std::mutex> lock(sessionCacheMutex_);
            auto now = std::chrono::steady_clock::now();
            if (now - lastCacheUpdate_ < CACHE_TIMEOUT) {
                auto it = sessionCache_.find(userId);
                if (it != sessionCache_.end()) {
                    auto& cachedSessions = it->second;
                    int startIdx = std::min(offset, static_cast<int>(cachedSessions.size()));
                    int endIdx = std::min(offset + limit, static_cast<int>(cachedSessions.size()));
                    
                    for (int i = startIdx; i < endIdx; ++i) {
                        sessions.push_back(cachedSessions[i]);
                    }
                    
                    LOG_DEBUG_JSON("Retrieved sessions from cache", {
                        {"component", "ChatSessionService"},
                        {"userId", userId},
                        {"sessionCount", sessions.size()}
                    });
                    
                    return sessions;
                }
            }
        }

        // 从数据库查询
        std::string sql = R"(
            SELECT s.session_id, s.type, s.participant_id, s.status, s.unread_count, 
                   s.is_pinned, s.last_message_id, s.last_message_content, 
                   s.last_message_sender, s.last_message_time, s.last_active_time, 
                   s.metadata, u.name as participant_name, u.avatar as participant_avatar
            FROM chat_sessions s
            LEFT JOIN users u ON s.participant_id = u.user_id AND s.type = 0
            WHERE s.user_id = $1 AND s.status != 3
            ORDER BY s.is_pinned DESC, s.last_active_time DESC
            LIMIT $2 OFFSET $3
        )";

        auto result = databaseService_->executeQuery(sql, {userId, std::to_string(limit), std::to_string(offset)});
        
        if (result.is_array()) {
            for (const auto& row : result) {
                SessionInfo info;
                info.sessionId = row.value("session_id", "");
                info.type = static_cast<SessionType>(row.value("type", 0));
                info.participantId = row.value("participant_id", "");
                info.participantName = row.value("participant_name", "");
                info.participantAvatar = row.value("participant_avatar", "");
                info.status = static_cast<SessionStatus>(row.value("status", 0));
                info.unreadCount = row.value("unread_count", 0);
                info.isPinned = row.value("is_pinned", false);
                info.lastMessageId = row.value("last_message_id", "");
                info.lastMessageContent = row.value("last_message_content", "");
                info.lastMessageSender = row.value("last_message_sender", "");
                
                // 解析元数据
                std::string metadataStr = row.value("metadata", "{}");
                try {
                    info.metadata = nlohmann::json::parse(metadataStr);
                } catch (...) {
                    info.metadata = nlohmann::json::object();
                }
                
                // 如果是群组会话，获取群组信息
                if (info.type == SessionType::GROUP && info.participantName.empty()) {
                    auto [groupName, groupAvatar] = getParticipantInfo(info.participantId, SessionType::GROUP);
                    info.participantName = groupName;
                    info.participantAvatar = groupAvatar;
                }
                
                sessions.push_back(info);
            }
        }

        // 更新缓存
        {
            std::lock_guard<std::mutex> lock(sessionCacheMutex_);
            if (offset == 0) {  // 只缓存第一页
                sessionCache_[userId] = sessions;
                lastCacheUpdate_ = std::chrono::steady_clock::now();
            }
        }

        LOG_INFO_JSON("Retrieved user sessions", {
            {"component", "ChatSessionService"},
            {"userId", userId},
            {"sessionCount", sessions.size()},
            {"limit", limit},
            {"offset", offset}
        });

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to retrieve user sessions", {
            {"component", "ChatSessionService"},
            {"userId", userId},
            {"error", e.what()}
        });
    }

    return sessions;
}

std::string ChatSessionService::createOrUpdateSession(const std::string& userId, 
                                                    const std::string& participantId,
                                                    SessionType type) {
    base::TraceGuard guard(base::TraceIdGenerator::generateTraceId());
    
    if (userId.empty() || participantId.empty()) {
        return "";
    }

    try {
        std::string sessionId = generateSessionId(userId, participantId, type);
        
        // 检查会话是否已存在
        std::string checkSql = "SELECT session_id FROM chat_sessions WHERE user_id = $1 AND participant_id = $2 AND type = $3";
        auto result = databaseService_->executeQuery(checkSql, {userId, participantId, std::to_string(static_cast<int>(type))});
        
        auto now = std::chrono::system_clock::now();
        
        if (!result.empty()) {
            // 更新现有会话
            std::string updateSql = R"(
                UPDATE chat_sessions 
                SET last_active_time = NOW(), status = 0
                WHERE user_id = $1 AND participant_id = $2 AND type = $3
            )";
            
            databaseService_->executeUpdate(updateSql, {userId, participantId, std::to_string(static_cast<int>(type))});
            
            LOG_INFO_JSON("Updated existing session", {
                {"component", "ChatSessionService"},
                {"userId", userId},
                {"participantId", participantId},
                {"sessionId", sessionId}
            });
        } else {
            // 创建新会话
            auto [participantName, participantAvatar] = getParticipantInfo(participantId, type);
            
            std::string insertSql = R"(
                INSERT INTO chat_sessions 
                (session_id, user_id, type, participant_id, status, unread_count, 
                 is_pinned, last_active_time, created_time, metadata)
                VALUES ($1, $2, $3, $4, 0, 0, false, NOW(), NOW(), '{}')
            )";
            
            databaseService_->executeUpdate(insertSql, {sessionId, userId, std::to_string(static_cast<int>(type)), participantId});
            
            // 更新统计
            {
                std::lock_guard<std::mutex> lock(statsMutex_);
                totalSessions_++;
                activeSessions_++;
            }
            
            LOG_INFO_JSON("Created new session", {
                {"component", "ChatSessionService"},
                {"userId", userId},
                {"participantId", participantId},
                {"sessionId", sessionId},
                {"type", static_cast<int>(type)}
            });
        }

        // 清除缓存
        {
            std::lock_guard<std::mutex> lock(sessionCacheMutex_);
            sessionCache_.erase(userId);
        }

        return sessionId;

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to create or update session", {
            {"component", "ChatSessionService"},
            {"userId", userId},
            {"participantId", participantId},
            {"error", e.what()}
        });
        return "";
    }
}

bool ChatSessionService::updateSessionLastMessage(const std::string& sessionId,
                                                 const std::string& messageId,
                                                 const std::string& content,
                                                 const std::string& senderId) {
    if (sessionId.empty() || messageId.empty()) {
        return false;
    }

    try {
        std::string sql = R"(
            UPDATE chat_sessions 
            SET last_message_id = $1, last_message_content = $2, 
                last_message_sender = $3, last_message_time = NOW(),
                last_active_time = NOW(),
                unread_count = CASE 
                    WHEN user_id != $4 THEN unread_count + 1 
                    ELSE unread_count 
                END
            WHERE session_id = $5
        )";
        
        int affected = databaseService_->executeUpdate(sql, {messageId, content, senderId, senderId, sessionId});
        
        if (affected > 0) {
            // 清除缓存
            {
                std::lock_guard<std::mutex> lock(sessionCacheMutex_);
                sessionCache_.clear();
            }
            
            LOG_INFO_JSON("Updated session last message", {
                {"component", "ChatSessionService"},
                {"sessionId", sessionId},
                {"messageId", messageId},
                {"senderId", senderId}
            });
            
            return true;
        }

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to update session last message", {
            {"component", "ChatSessionService"},
            {"sessionId", sessionId},
            {"messageId", messageId},
            {"error", e.what()}
        });
    }

    return false;
}

bool ChatSessionService::markSessionAsRead(const std::string& userId, const std::string& sessionId) {
    if (userId.empty() || sessionId.empty()) {
        return false;
    }

    try {
        std::string sql = R"(
            UPDATE chat_sessions 
            SET unread_count = 0, last_active_time = NOW()
            WHERE user_id = $1 AND session_id = $2
        )";
        
        int affected = databaseService_->executeUpdate(sql, {userId, sessionId});
        
        if (affected > 0) {
            // 清除缓存
            {
                std::lock_guard<std::mutex> lock(sessionCacheMutex_);
                sessionCache_.erase(userId);
            }
            
            LOG_INFO_JSON("Marked session as read", {
                {"component", "ChatSessionService"},
                {"userId", userId},
                {"sessionId", sessionId}
            });
            
            // 通知客户端会话状态更新
            auto sessionInfo = getSessionInfo(userId, sessionId);
            if (sessionInfo) {
                notifySessionUpdate(userId, *sessionInfo);
            }
            
            return true;
        }

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to mark session as read", {
            {"component", "ChatSessionService"},
            {"userId", userId},
            {"sessionId", sessionId},
            {"error", e.what()}
        });
    }

    return false;
}

bool ChatSessionService::setSessionStatus(const std::string& userId, const std::string& sessionId, 
                                         SessionStatus status) {
    if (userId.empty() || sessionId.empty()) {
        return false;
    }

    try {
        std::string sql = R"(
            UPDATE chat_sessions 
            SET status = $1, last_active_time = NOW()
            WHERE user_id = $2 AND session_id = $3
        )";
        
        int affected = databaseService_->executeUpdate(sql, {std::to_string(static_cast<int>(status)), userId, sessionId});
        
        if (affected > 0) {
            // 清除缓存
            {
                std::lock_guard<std::mutex> lock(sessionCacheMutex_);
                sessionCache_.erase(userId);
            }
            
            LOG_INFO_JSON("Updated session status", {
                {"component", "ChatSessionService"},
                {"userId", userId},
                {"sessionId", sessionId},
                {"status", static_cast<int>(status)}
            });
            
            return true;
        }

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to update session status", {
            {"component", "ChatSessionService"},
            {"userId", userId},
            {"sessionId", sessionId},
            {"error", e.what()}
        });
    }

    return false;
}

bool ChatSessionService::pinSession(const std::string& userId, const std::string& sessionId, bool pinned) {
    if (userId.empty() || sessionId.empty()) {
        return false;
    }

    try {
        std::string sql = R"(
            UPDATE chat_sessions 
            SET is_pinned = $1, last_active_time = NOW()
            WHERE user_id = $2 AND session_id = $3
        )";
        
        int affected = databaseService_->executeUpdate(sql, {pinned ? "true" : "false", userId, sessionId});
        
        if (affected > 0) {
            // 清除缓存
            {
                std::lock_guard<std::mutex> lock(sessionCacheMutex_);
                sessionCache_.erase(userId);
            }
            
            LOG_INFO_JSON("Updated session pin status", {
                {"component", "ChatSessionService"},
                {"userId", userId},
                {"sessionId", sessionId},
                {"pinned", pinned}
            });
            
            return true;
        }

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to update session pin status", {
            {"component", "ChatSessionService"},
            {"userId", userId},
            {"sessionId", sessionId},
            {"error", e.what()}
        });
    }

    return false;
}

bool ChatSessionService::deleteSession(const std::string& userId, const std::string& sessionId) {
    if (userId.empty() || sessionId.empty()) {
        return false;
    }

    try {
        std::string sql = "DELETE FROM chat_sessions WHERE user_id = $1 AND session_id = $2";
        
        int affected = databaseService_->executeUpdate(sql, {userId, sessionId});
        
        if (affected > 0) {
            // 清除缓存
            {
                std::lock_guard<std::mutex> lock(sessionCacheMutex_);
                sessionCache_.erase(userId);
            }
            
            // 更新统计
            {
                std::lock_guard<std::mutex> lock(statsMutex_);
                if (activeSessions_ > 0) {
                    activeSessions_--;
                }
            }
            
            LOG_INFO_JSON("Deleted session", {
                {"component", "ChatSessionService"},
                {"userId", userId},
                {"sessionId", sessionId}
            });
            
            return true;
        }

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to delete session", {
            {"component", "ChatSessionService"},
            {"userId", userId},
            {"sessionId", sessionId},
            {"error", e.what()}
        });
    }

    return false;
}

std::vector<SessionInfo> ChatSessionService::searchSessions(const std::string& userId, 
                                                          const std::string& keyword,
                                                          int limit) {
    std::vector<SessionInfo> sessions;
    
    if (userId.empty() || keyword.empty() || limit <= 0) {
        return sessions;
    }

    try {
        std::string sql = R"(
            SELECT s.session_id, s.type, s.participant_id, s.status, s.unread_count, 
                   s.is_pinned, s.last_message_id, s.last_message_content, 
                   s.last_message_sender, s.last_message_time, s.last_active_time, 
                   s.metadata, u.name as participant_name, u.avatar as participant_avatar
            FROM chat_sessions s
            LEFT JOIN users u ON s.participant_id = u.user_id AND s.type = 0
            WHERE s.user_id = $1 AND s.status != 3
            AND (u.name ILIKE $2 OR s.last_message_content ILIKE $2)
            ORDER BY s.last_active_time DESC
            LIMIT $3
        )";

        std::string searchPattern = "%" + keyword + "%";
        auto result = databaseService_->executeQuery(sql, {userId, searchPattern, std::to_string(limit)});
        
        if (result.is_array()) {
            for (const auto& row : result) {
                SessionInfo info = SessionInfo::fromJson(row);
                sessions.push_back(info);
            }
        }

        LOG_INFO_JSON("Searched sessions", {
            {"component", "ChatSessionService"},
            {"userId", userId},
            {"keyword", keyword},
            {"resultCount", sessions.size()}
        });

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to search sessions", {
            {"component", "ChatSessionService"},
            {"userId", userId},
            {"keyword", keyword},
            {"error", e.what()}
        });
    }

    return sessions;
}

std::optional<SessionInfo> ChatSessionService::getSessionInfo(const std::string& userId, 
                                                            const std::string& sessionId) {
    if (userId.empty() || sessionId.empty()) {
        return std::nullopt;
    }

    try {
        std::string sql = R"(
            SELECT s.session_id, s.type, s.participant_id, s.status, s.unread_count, 
                   s.is_pinned, s.last_message_id, s.last_message_content, 
                   s.last_message_sender, s.last_message_time, s.last_active_time, 
                   s.metadata, u.name as participant_name, u.avatar as participant_avatar
            FROM chat_sessions s
            LEFT JOIN users u ON s.participant_id = u.user_id AND s.type = 0
            WHERE s.user_id = $1 AND s.session_id = $2
        )";

        auto result = databaseService_->executeQuery(sql, {userId, sessionId});
        
        if (result.is_array() && !result.empty()) {
            return SessionInfo::fromJson(result[0]);
        }

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to get session info", {
            {"component", "ChatSessionService"},
            {"userId", userId},
            {"sessionId", sessionId},
            {"error", e.what()}
        });
    }

    return std::nullopt;
}

int ChatSessionService::getTotalUnreadCount(const std::string& userId) {
    if (userId.empty()) {
        return 0;
    }

    try {
        std::string sql = "SELECT SUM(unread_count) as total FROM chat_sessions WHERE user_id = $1 AND status != 3";
        auto result = databaseService_->executeQuery(sql, {userId});
        
        if (result.is_array() && !result.empty() && result[0].contains("total")) {
            return result[0]["total"].get<int>();
        }

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to get total unread count", {
            {"component", "ChatSessionService"},
            {"userId", userId},
            {"error", e.what()}
        });
    }

    return 0;
}

nlohmann::json ChatSessionService::getServiceStats() const {
    std::lock_guard<std::mutex> lock(statsMutex_);

    // sessionCache_ 的写入方使用 sessionCacheMutex_，读取必须用同一把锁
    std::size_t cacheSize;
    {
        std::lock_guard<std::mutex> cacheLock(sessionCacheMutex_);
        cacheSize = sessionCache_.size();
    }

    return {
        {"initialized", initialized_},
        {"totalSessions", totalSessions_},
        {"activeSessions", activeSessions_},
        {"totalMessages", totalMessages_},
        {"cacheSize", cacheSize}
    };
}

int ChatSessionService::cleanupExpiredSessions(int daysBefore) {
    try {
        std::string sql = R"(
            DELETE FROM chat_sessions 
            WHERE status = 1 AND last_active_time < NOW() - make_interval(days => $1::int)
        )";
        
        int affected = databaseService_->executeUpdate(sql, {std::to_string(daysBefore)});
        
        if (affected > 0) {
            // 清除缓存
            {
                std::lock_guard<std::mutex> lock(sessionCacheMutex_);
                sessionCache_.clear();
            }
            
            LOG_INFO_JSON("Cleaned up expired sessions", {
                {"component", "ChatSessionService"},
                {"deletedSessions", affected},
                {"daysBefore", daysBefore}
            });
        }
        
        return affected;

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to cleanup expired sessions", {
            {"component", "ChatSessionService"},
            {"daysBefore", daysBefore},
            {"error", e.what()}
        });
        return 0;
    }
}

// 私有方法实现
std::string ChatSessionService::generateSessionId(const std::string& userId, 
                                                 const std::string& participantId,
                                                 SessionType type) {
    // 生成确定性的会话ID，使同一对话双方有相同的会话ID
    std::string combined;
    if (type == SessionType::PRIVATE) {
        // 对于私聊，确保ID的顺序一致
        if (userId < participantId) {
            combined = userId + "_" + participantId;
        } else {
            combined = participantId + "_" + userId;
        }
        combined += "_private";
    } else {
        // 对于群组，直接使用群组ID
        combined = participantId + "_group";
    }
    
    // 简单的哈希生成（实际项目中应使用更强的哈希算法）
    std::hash<std::string> hasher;
    size_t hash = hasher(combined);
    return "session_" + std::to_string(hash);
}

bool ChatSessionService::createSessionTables() {
    try {
        std::string createSessionsTable = R"(
            CREATE TABLE IF NOT EXISTS chat_sessions (
                session_id VARCHAR(255) PRIMARY KEY,
                user_id VARCHAR(255) NOT NULL,
                type INTEGER NOT NULL,
                participant_id VARCHAR(255) NOT NULL,
                status INTEGER DEFAULT 0,
                unread_count INTEGER DEFAULT 0,
                is_pinned BOOLEAN DEFAULT FALSE,
                last_message_id VARCHAR(255),
                last_message_content TEXT,
                last_message_sender VARCHAR(255),
                last_message_time TIMESTAMP,
                last_active_time TIMESTAMP DEFAULT NOW(),
                created_time TIMESTAMP DEFAULT NOW(),
                metadata TEXT DEFAULT '{}',
                UNIQUE(user_id, participant_id, type)
            )
        )";

        std::string createIndexes = R"(
            CREATE INDEX IF NOT EXISTS idx_chat_sessions_user_id ON chat_sessions(user_id);
            CREATE INDEX IF NOT EXISTS idx_chat_sessions_active_time ON chat_sessions(last_active_time);
            CREATE INDEX IF NOT EXISTS idx_chat_sessions_status ON chat_sessions(status);
        )";

        databaseService_->executeUpdate(createSessionsTable);
        databaseService_->executeUpdate(createIndexes);

        LOG_INFO_JSON("Chat session tables created successfully", {
            {"action", "create_tables"},
            {"component", "ChatSessionService"}
        });

        return true;

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to create session tables", {
            {"component", "ChatSessionService"},
            {"error", e.what()}
        });
        return false;
    }
}

std::pair<std::string, std::string> ChatSessionService::getParticipantInfo(const std::string& participantId, 
                                                                          SessionType type) {
    try {
        if (type == SessionType::PRIVATE) {
            // 查询用户信息
            std::string sql = "SELECT name, avatar FROM users WHERE user_id = $1";
            auto result = databaseService_->executeQuery(sql, {participantId});
            
            if (result.is_array() && !result.empty()) {
                std::string name = result[0].value("name", participantId);
                std::string avatar = result[0].value("avatar", "");
                return {name, avatar};
            }
        } else {
            // 查询群组信息
            std::string sql = "SELECT group_name, group_avatar FROM chat_groups WHERE group_id = $1";
            auto result = databaseService_->executeQuery(sql, {participantId});
            
            if (result.is_array() && !result.empty()) {
                std::string name = result[0].value("group_name", participantId);
                std::string avatar = result[0].value("group_avatar", "");
                return {name, avatar};
            }
        }
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to get participant info", {
            {"component", "ChatSessionService"},
            {"participantId", participantId},
            {"type", static_cast<int>(type)},
            {"error", e.what()}
        });
    }
    
    return {participantId, ""};  // 默认返回ID作为名称
}

void ChatSessionService::notifySessionUpdate(const std::string& userId, const SessionInfo& sessionInfo) {
    try {
        if (webSocketHandler_ && webSocketHandler_->isUserOnline(userId)) {
            nlohmann::json notification = {
                {"type", "session_update"},
                {"action", "session_changed"},
                {"sessionInfo", sessionInfo.toJson()},
                {"timestamp", std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::system_clock::now().time_since_epoch()).count()}
            };
            
            ChatMessage notifyMessage;
            notifyMessage.content = notification.dump();
            notifyMessage.type = ChatMessageType::SYSTEM;
            
            webSocketHandler_->sendMessageToUser(userId, notifyMessage);
        }
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to notify session update", {
            {"component", "ChatSessionService"},
            {"userId", userId},
            {"error", e.what()}
        });
    }
}

} // namespace chat
