#pragma once

#include "ChatWebSocketHandler.h"
#include "base/DatabaseService.h"
#include "base/StructuredLogger.h"
#include <nlohmann/json.hpp>
#include <memory>
#include <string>
#include <vector>

namespace chat {

/**
 * @brief 消息发送结果枚举
 */
enum class MessageSendResult {
    SUCCESS,              // 发送成功
    INVALID_MESSAGE,      // 消息格式无效
    PERMISSION_DENIED,    // 权限被拒绝
    DATABASE_ERROR,       // 数据库错误
    WEBSOCKET_ERROR       // WebSocket发送错误
};

/**
 * @brief 聊天消息服务
 * 
 * 负责聊天消息的持久化、路由和历史管理
 */
class ChatMessageService {
public:
    /**
     * @brief 构造函数
     * @param dbService 数据库服务
     * @param wsHandler WebSocket处理器
     */
    ChatMessageService(std::shared_ptr<base::IDatabaseService> dbService,
                      std::shared_ptr<ChatWebSocketHandler> wsHandler);

    /**
     * @brief 析构函数
     */
    ~ChatMessageService();

    /**
     * @brief 初始化消息服务
     * @return 是否成功
     */
    bool initialize();

    /**
     * @brief 发送消息
     * @param message 聊天消息
     * @return 发送结果
     */
    MessageSendResult sendMessage(const ChatMessage& message);

    /**
     * @brief 获取消息历史
     * @param userId 用户ID
     * @param conversationId 会话ID
     * @param beforeMessageId 在此消息之前的消息ID（用于分页）
     * @param limit 限制数量
     * @return 消息列表
     */
    std::vector<ChatMessage> getMessageHistory(const std::string& userId, 
                                               const std::string& conversationId, 
                                               const std::string& beforeMessageId = "", 
                                               int limit = 50);

    /**
     * @brief 标记消息为已读
     * @param userId 用户ID
     * @param messageIds 消息ID列表
     * @return 是否成功
     */
    bool markMessagesAsRead(const std::string& userId, 
                           const std::vector<std::string>& messageIds);

    /**
     * @brief 获取未读消息数量
     * @param userId 用户ID
     * @return 未读消息数量
     */
    int getUnreadMessageCount(const std::string& userId);

    /**
     * @brief 获取用户的会话列表
     * @param userId 用户ID
     * @return 会话信息列表
     */
    std::vector<nlohmann::json> getUserConversations(const std::string& userId);

    /**
     * @brief 删除消息
     * @param messageId 消息ID
     * @param userId 用户ID（只能删除自己发送的消息）
     * @return 是否成功
     */
    bool deleteMessage(const std::string& messageId, const std::string& userId);

    /**
     * @brief 搜索消息
     * @param userId 用户ID
     * @param query 搜索关键词
     * @param conversationId 会话ID（可选）
     * @param limit 限制数量
     * @return 搜索结果
     */
    std::vector<ChatMessage> searchMessages(const std::string& userId, 
                                           const std::string& query, 
                                           const std::string& conversationId = "", 
                                           int limit = 50);

    /**
     * @brief 获取服务统计信息
     * @return 统计信息JSON
     */
    nlohmann::json getServiceStats() const;

private:
    /**
     * @brief 验证消息格式
     * @param message 聊天消息
     * @return 是否有效
     */
    bool validateMessage(const ChatMessage& message) const;

    /**
     * @brief 检查消息权限
     * @param message 聊天消息
     * @return 是否有权限
     */
    bool checkMessagePermissions(const ChatMessage& message) const;

    /**
     * @brief 保存消息到数据库
     * @param message 聊天消息
     * @return 是否成功
     */
    bool saveMessageToDatabase(const ChatMessage& message);

    /**
     * @brief 创建消息表
     * @return 是否成功
     */
    bool createMessageTables();

    // 私有成员变量
    std::shared_ptr<base::IDatabaseService> databaseService_;
    std::shared_ptr<ChatWebSocketHandler> webSocketHandler_;
    bool initialized_;
};

// 辅助函数
std::string messageResultToString(MessageSendResult result);

} // namespace chat
