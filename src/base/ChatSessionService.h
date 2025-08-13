#pragma once

#include "base/DatabaseService.h"
#include "base/StructuredLogger.h"
#include "ChatWebSocketHandler.h"
#include <nlohmann/json.hpp>
#include <memory>
#include <string>
#include <vector>
#include <unordered_map>
#include <mutex>
#include <chrono>

// 架构决策:
// 1. 理由: 会话管理需要追踪用户间的对话状态、最后活跃时间和未读消息统计
// 2. 备选方案评估: 考虑过集成到ChatMessageService，但分离职责更符合单一责任原则
// 3. 上下文引用: 复用 DatabaseService, WebSocketHandler进行数据持久化和实时通知

namespace chat {

/**
 * @brief 会话类型
 */
enum class SessionType {
    PRIVATE,    // 一对一私聊
    GROUP       // 群组聊天
};

/**
 * @brief 会话状态
 */
enum class SessionStatus {
    ACTIVE,     // 活跃
    ARCHIVED,   // 已归档
    MUTED,      // 已静音
    BLOCKED     // 已屏蔽
};

/**
 * @brief 会话信息结构
 */
struct SessionInfo {
    std::string sessionId;          // 会话ID
    SessionType type;               // 会话类型
    std::string participantId;      // 对话方ID（群组ID或用户ID）
    std::string participantName;    // 对话方名称
    std::string participantAvatar;  // 对话方头像URL
    
    // 最后消息信息
    std::string lastMessageId;     // 最后一条消息ID
    std::string lastMessageContent; // 最后一条消息内容
    std::string lastMessageSender; // 最后一条消息发送者
    std::chrono::system_clock::time_point lastMessageTime; // 最后消息时间
    
    // 状态信息
    SessionStatus status;           // 会话状态
    int unreadCount;               // 未读消息数
    bool isPinned;                 // 是否置顶
    std::chrono::system_clock::time_point lastActiveTime; // 最后活跃时间
    
    // 元数据
    nlohmann::json metadata;       // 额外元数据
    
    SessionInfo() : type(SessionType::PRIVATE), status(SessionStatus::ACTIVE), 
                   unreadCount(0), isPinned(false), metadata(nlohmann::json::object()) {}
    
    // JSON序列化
    nlohmann::json toJson() const;
    static SessionInfo fromJson(const nlohmann::json& json);
};

/**
 * @brief 聊天会话服务
 * 
 * 负责管理用户的聊天会话状态、会话列表和会话相关操作
 */
class ChatSessionService {
public:
    /**
     * @brief 构造函数
     * @param dbService 数据库服务
     * @param wsHandler WebSocket处理器
     */
    ChatSessionService(std::shared_ptr<base::IDatabaseService> dbService,
                      std::shared_ptr<ChatWebSocketHandler> wsHandler);

    /**
     * @brief 析构函数
     */
    ~ChatSessionService();

    /**
     * @brief 初始化会话服务
     * @return 是否成功
     */
    bool initialize();

    /**
     * @brief 获取用户的会话列表
     * @param userId 用户ID
     * @param limit 限制数量
     * @param offset 偏移量
     * @return 会话信息列表
     */
    std::vector<SessionInfo> getUserSessions(const std::string& userId, 
                                           int limit = 50, int offset = 0);

    /**
     * @brief 创建或更新会话
     * @param userId 用户ID
     * @param participantId 对话方ID
     * @param type 会话类型
     * @return 会话ID
     */
    std::string createOrUpdateSession(const std::string& userId, 
                                    const std::string& participantId,
                                    SessionType type);

    /**
     * @brief 更新会话最后消息
     * @param sessionId 会话ID
     * @param messageId 消息ID
     * @param content 消息内容
     * @param senderId 发送者ID
     * @return 是否成功
     */
    bool updateSessionLastMessage(const std::string& sessionId,
                                const std::string& messageId,
                                const std::string& content,
                                const std::string& senderId);

    /**
     * @brief 标记会话为已读
     * @param userId 用户ID
     * @param sessionId 会话ID
     * @return 是否成功
     */
    bool markSessionAsRead(const std::string& userId, const std::string& sessionId);

    /**
     * @brief 设置会话状态
     * @param userId 用户ID
     * @param sessionId 会话ID
     * @param status 会话状态
     * @return 是否成功
     */
    bool setSessionStatus(const std::string& userId, const std::string& sessionId, 
                         SessionStatus status);

    /**
     * @brief 设置会话置顶状态
     * @param userId 用户ID
     * @param sessionId 会话ID
     * @param pinned 是否置顶
     * @return 是否成功
     */
    bool pinSession(const std::string& userId, const std::string& sessionId, bool pinned);

    /**
     * @brief 删除会话
     * @param userId 用户ID
     * @param sessionId 会话ID
     * @return 是否成功
     */
    bool deleteSession(const std::string& userId, const std::string& sessionId);

    /**
     * @brief 搜索会话
     * @param userId 用户ID
     * @param keyword 关键词
     * @param limit 限制数量
     * @return 会话信息列表
     */
    std::vector<SessionInfo> searchSessions(const std::string& userId, 
                                          const std::string& keyword,
                                          int limit = 20);

    /**
     * @brief 获取会话详情
     * @param userId 用户ID
     * @param sessionId 会话ID
     * @return 会话信息
     */
    std::optional<SessionInfo> getSessionInfo(const std::string& userId, 
                                            const std::string& sessionId);

    /**
     * @brief 获取用户总未读消息数
     * @param userId 用户ID
     * @return 未读消息总数
     */
    int getTotalUnreadCount(const std::string& userId);

    /**
     * @brief 获取服务统计信息
     * @return 统计信息JSON对象
     */
    nlohmann::json getServiceStats() const;

    /**
     * @brief 清理过期会话（定期清理任务）
     * @param daysBefore 清理多少天前的归档会话
     * @return 清理的会话数量
     */
    int cleanupExpiredSessions(int daysBefore = 30);

private:
    /**
     * @brief 生成会话ID
     * @param userId 用户ID
     * @param participantId 对话方ID
     * @param type 会话类型
     * @return 会话ID
     */
    std::string generateSessionId(const std::string& userId, 
                                const std::string& participantId,
                                SessionType type);

    /**
     * @brief 创建会话表
     * @return 是否成功
     */
    bool createSessionTables();

    /**
     * @brief 获取对话方信息
     * @param participantId 对话方ID
     * @param type 会话类型
     * @return 对话方信息（名称、头像）
     */
    std::pair<std::string, std::string> getParticipantInfo(const std::string& participantId, 
                                                          SessionType type);

    /**
     * @brief 通知会话更新
     * @param userId 用户ID
     * @param sessionInfo 会话信息
     */
    void notifySessionUpdate(const std::string& userId, const SessionInfo& sessionInfo);

    // 私有成员变量
    std::shared_ptr<base::IDatabaseService> databaseService_;
    std::shared_ptr<ChatWebSocketHandler> webSocketHandler_;
    bool initialized_;
    
    // 会话缓存（内存优化）
    mutable std::mutex sessionCacheMutex_;
    std::unordered_map<std::string, std::vector<SessionInfo>> sessionCache_; // userId -> sessions
    std::chrono::steady_clock::time_point lastCacheUpdate_;
    static constexpr auto CACHE_TIMEOUT = std::chrono::minutes(5);
    
    // 统计信息
    mutable std::mutex statsMutex_;
    size_t totalSessions_;
    size_t activeSessions_;
    size_t totalMessages_;
};

} // namespace chat
