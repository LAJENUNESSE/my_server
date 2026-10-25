#pragma once

#include "net/WebSocketManager.h"
#include "base/StructuredLogger.h"
#include <nlohmann/json.hpp>
#include <memory>
#include <unordered_map>
#include <mutex>
#include <string>

// 架构决策:
// 1. 理由: 聊天功能需要长连接保持和实时消息分发，现有WebSocket框架是理想基础
// 2. 备选方案评估: 考虑过MQTT协议，但WebSocket已经满足需求且可以复用现有代码
// 3. 上下文引用: 复用 WebSocketManager, WebSocketConnection, StructuredLogger

// 前向声明：注意必须位于 namespace chat 之外，否则形成 chat::base 遮蔽全局 ::base
namespace base { class SecurityService; }

namespace chat {

/**
 * @brief 聊天消息类型
 */
enum class ChatMessageType {
    TEXT,           // 文本消息
    IMAGE,          // 图片消息
    FILE,           // 文件消息
    VOICE,          // 语音消息
    SYSTEM,         // 系统消息
    HEARTBEAT       // 心跳消息
};

/**
 * @brief 聊天消息结构
 */
struct ChatMessage {
    std::string messageId;
    std::string senderId;
    std::string receiverId;
    std::string conversationId;  // 会话ID（私聊时为用户ID，群聊时为群组ID）
    ChatMessageType type;
    std::string content;
    std::string timestamp;
    nlohmann::json metadata;     // 额外元数据（如文件大小、图片尺寸等）
    
    // 转换为JSON格式
    nlohmann::json toJson() const;
    
    // 从JSON构造
    static ChatMessage fromJson(const nlohmann::json& json);
};

/**
 * @brief 聊天用户连接信息
 */
struct ChatUserConnection {
    std::string userId;
    std::string displayName;
    std::shared_ptr<net::WebSocketConnection> wsConnection;
    std::chrono::steady_clock::time_point lastHeartbeat;
    bool isOnline;
    
    ChatUserConnection(const std::string& uid,
                       std::shared_ptr<net::WebSocketConnection> conn,
                       const std::string& name = "")
        : userId(uid),
          displayName(name.empty() ? uid : name),
          wsConnection(conn),
          lastHeartbeat(std::chrono::steady_clock::now()),
          isOnline(true) {}
};

/**
 * @brief 聊天WebSocket处理器
 * 扩展现有WebSocket管理器实现聊天功能
 */
class ChatWebSocketHandler {
public:
    ChatWebSocketHandler();
    ~ChatWebSocketHandler();

    // 禁止拷贝和移动
    ChatWebSocketHandler(const ChatWebSocketHandler&) = delete;
    ChatWebSocketHandler& operator=(const ChatWebSocketHandler&) = delete;
    ChatWebSocketHandler(ChatWebSocketHandler&&) = delete;
    ChatWebSocketHandler& operator=(ChatWebSocketHandler&&) = delete;

    /**
     * @brief 初始化聊天WebSocket处理器
     * @return 是否成功
     */
    bool initialize();

    /**
     * @brief 设置WebSocket管理器
     * @param manager WebSocket管理器
     */
    void setWebSocketManager(std::shared_ptr<net::WebSocketManager> manager);

    /**
     * @brief 设置安全服务（用于 WebSocket 认证时校验 JWT token）
     * 未设置时 auth 消息退化为仅信任客户端上报的 userId
     * @param securityService 安全服务
     */
    void setSecurityService(std::shared_ptr<base::SecurityService> securityService);

    /**
     * @brief 获取WebSocket回调处理器
     * @return WebSocket回调结构
     */
    net::WebSocketCallbacks getCallbacks();

    /**
     * @brief 注册用户连接
     * @param userId 用户ID
     * @param connection WebSocket连接
     * @return 是否成功
     */
    bool registerUserConnection(const std::string& userId,
                                std::shared_ptr<net::WebSocketConnection> connection,
                                const std::string& displayName = "");

    /**
     * @brief 注销用户连接
     * @param userId 用户ID
     */
    // 注销指定用户的所有连接（兼容旧接口）
    void unregisterUserConnection(const std::string& userId);

    // 注销指定连接（推荐）：用于连接关闭时精准清理
    void unregisterConnection(const std::string& connectionId);

    /**
     * @brief 发送消息给指定用户
     * @param targetUserId 目标用户ID
     * @param message 聊天消息
     * @return 是否成功
     */
    bool sendMessageToUser(const std::string& targetUserId, const ChatMessage& message);

    /**
     * @brief 广播消息给多个用户
     * @param userIds 用户ID列表
     * @param message 聊天消息
     * @return 成功发送的用户数量
     */
    int broadcastMessage(const std::vector<std::string>& userIds, const ChatMessage& message);

    /**
     * @brief 获取在线用户列表
     * @return 在线用户ID列表
     */
    std::vector<std::string> getOnlineUsers() const;

    /**
     * @brief 检查用户是否在线
     * @param userId 用户ID
     * @return 是否在线
     */
    bool isUserOnline(const std::string& userId) const;

    /**
     * @brief 获取连接统计信息
     * @return 统计信息JSON对象
     */
    nlohmann::json getConnectionStats() const;

private:
    // WebSocket事件处理函数
    void onConnectionOpen(std::shared_ptr<net::WebSocketConnection> connection);
    void onMessageReceived(std::shared_ptr<net::WebSocketConnection> connection, 
                          const net::WebSocketMessage& message);
    void onConnectionClose(std::shared_ptr<net::WebSocketConnection> connection, 
                          net::WebSocketCloseCode closeCode, const std::string& reason);
    void onConnectionError(std::shared_ptr<net::WebSocketConnection> connection, 
                          const std::string& error);

    // 消息处理函数
    void handleChatMessage(const std::string& senderId,
                           const std::string& senderConnectionId,
                           const nlohmann::json& messageJson);
    void handleHeartbeat(const std::string& userId, const std::string& connectionId);
    void handleUserAuth(std::shared_ptr<net::WebSocketConnection> connection, 
                       const nlohmann::json& authData);

    // 心跳检查
    void startHeartbeatChecker();
    void checkHeartbeats();

    void notifyUserStatusChange(const std::string& userId,
                                const std::string& displayName,
                                bool joined);
    void sendOnlineUsersSnapshot(std::shared_ptr<net::WebSocketConnection> connection);
    std::vector<std::string> collectOnlineDisplayNames() const;

    // 私有成员变量
    mutable std::mutex connectionsMutex_;
    // 支持单用户多连接：userId -> (connectionId -> ChatUserConnection)
    std::unordered_map<std::string, std::unordered_map<std::string, std::unique_ptr<ChatUserConnection>>> userConnections_;
    std::unordered_map<std::string, std::string> connectionToUser_; // connectionId -> userId
    std::unordered_map<std::string, std::string> connectionRooms_;
    
    std::shared_ptr<net::WebSocketManager> webSocketManager_;
    std::shared_ptr<base::SecurityService> securityService_;
    bool initialized_;
    
    // 心跳检查相关
    std::atomic<bool> heartbeatRunning_;
    std::thread heartbeatThread_;
    static constexpr auto HEARTBEAT_TIMEOUT = std::chrono::seconds(30);
    static constexpr auto HEARTBEAT_CHECK_INTERVAL = std::chrono::seconds(10);
};

} // namespace chat
