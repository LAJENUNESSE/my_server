#pragma once

#include "ChatMessageService.h"
#include "base/DatabaseService.h"
#include "base/StructuredLogger.h"
#include <nlohmann/json.hpp>
#include <memory>
#include <string>
#include <vector>
#include <unordered_set>

// 架构决策:
// 1. 理由: 群组聊天需要在现有聊天基础上扩展多用户管理和权限控制
// 2. 备选方案评估: 考虑过集成到ChatMessageService，但分离职责更符合单一责任原则
// 3. 上下文引用: 复用 ChatMessageService, DatabaseService, WebSocketManager房间功能

namespace chat {

/**
 * @brief 群组角色枚举
 */
enum class GroupRole {
    MEMBER,     // 普通成员
    ADMIN,      // 管理员
    OWNER       // 群主
};

/**
 * @brief 群组成员信息
 */
struct GroupMember {
    std::string userId;
    std::string username;
    GroupRole role;
    std::string joinTime;
    bool isOnline;
    
    nlohmann::json toJson() const;
    static GroupMember fromJson(const nlohmann::json& json);
};

/**
 * @brief 群组信息
 */
struct GroupInfo {
    std::string groupId;
    std::string groupName;
    std::string description;
    std::string ownerId;
    std::string createTime;
    int maxMembers;
    bool isPublic;
    nlohmann::json settings; // 群组设置（如禁言、审核等）
    
    nlohmann::json toJson() const;
    static GroupInfo fromJson(const nlohmann::json& json);
};

/**
 * @brief 群组操作结果枚举
 */
enum class GroupOperationResult {
    SUCCESS,                // 操作成功
    GROUP_NOT_FOUND,       // 群组不存在
    PERMISSION_DENIED,     // 权限不足
    USER_NOT_IN_GROUP,     // 用户不在群组中
    USER_ALREADY_IN_GROUP, // 用户已在群组中
    GROUP_FULL,            // 群组已满
    INVALID_PARAMETER,     // 参数无效
    DATABASE_ERROR         // 数据库错误
};

/**
 * @brief 群组聊天服务
 * 
 * 负责群组的创建、管理、成员管理和群组消息分发
 */
class GroupChatService {
public:
    /**
     * @brief 构造函数
     * @param dbService 数据库服务
     * @param chatService 聊天消息服务
     * @param wsHandler WebSocket处理器
     */
    GroupChatService(std::shared_ptr<base::IDatabaseService> dbService,
                     std::shared_ptr<ChatMessageService> chatService,
                     std::shared_ptr<ChatWebSocketHandler> wsHandler);

    /**
     * @brief 析构函数
     */
    ~GroupChatService();

    /**
     * @brief 初始化服务
     * @return 是否成功
     */
    bool initialize();

    /**
     * @brief 创建群组
     * @param ownerId 群主ID
     * @param groupName 群组名称
     * @param description 群组描述
     * @param isPublic 是否公开
     * @param maxMembers 最大成员数
     * @return 群组ID（失败返回空字符串）
     */
    std::string createGroup(const std::string& ownerId,
                           const std::string& groupName,
                           const std::string& description = "",
                           bool isPublic = true,
                           int maxMembers = 500);

    /**
     * @brief 解散群组
     * @param groupId 群组ID
     * @param userId 用户ID（必须是群主）
     * @return 操作结果
     */
    GroupOperationResult dissolveGroup(const std::string& groupId, const std::string& userId);

    /**
     * @brief 加入群组
     * @param groupId 群组ID
     * @param userId 用户ID
     * @return 操作结果
     */
    GroupOperationResult joinGroup(const std::string& groupId, const std::string& userId);

    /**
     * @brief 离开群组
     * @param groupId 群组ID
     * @param userId 用户ID
     * @return 操作结果
     */
    GroupOperationResult leaveGroup(const std::string& groupId, const std::string& userId);

    /**
     * @brief 踢出群组成员
     * @param groupId 群组ID
     * @param targetUserId 目标用户ID
     * @param operatorId 操作者ID（必须是管理员或群主）
     * @return 操作结果
     */
    GroupOperationResult kickMember(const std::string& groupId, 
                                   const std::string& targetUserId,
                                   const std::string& operatorId);

    /**
     * @brief 设置群组成员角色
     * @param groupId 群组ID
     * @param targetUserId 目标用户ID
     * @param newRole 新角色
     * @param operatorId 操作者ID（必须是群主或管理员）
     * @return 操作结果
     */
    GroupOperationResult setMemberRole(const std::string& groupId,
                                      const std::string& targetUserId,
                                      GroupRole newRole,
                                      const std::string& operatorId);

    /**
     * @brief 发送群组消息
     * @param groupId 群组ID
     * @param senderId 发送者ID
     * @param content 消息内容
     * @param messageType 消息类型
     * @return 发送结果
     */
    MessageSendResult sendGroupMessage(const std::string& groupId,
                                      const std::string& senderId,
                                      const std::string& content,
                                      ChatMessageType messageType = ChatMessageType::TEXT);

    /**
     * @brief 获取群组信息
     * @param groupId 群组ID
     * @return 群组信息（失败返回空）
     */
    std::optional<GroupInfo> getGroupInfo(const std::string& groupId);

    /**
     * @brief 获取群组成员列表
     * @param groupId 群组ID
     * @param userId 请求用户ID（用于权限检查）
     * @return 成员列表
     */
    std::vector<GroupMember> getGroupMembers(const std::string& groupId, const std::string& userId);

    /**
     * @brief 获取用户加入的群组列表
     * @param userId 用户ID
     * @return 群组列表
     */
    std::vector<GroupInfo> getUserGroups(const std::string& userId);

    /**
     * @brief 搜索公开群组
     * @param keyword 搜索关键词
     * @param limit 限制数量
     * @return 群组列表
     */
    std::vector<GroupInfo> searchPublicGroups(const std::string& keyword, int limit = 20);

    /**
     * @brief 获取群组消息历史
     * @param groupId 群组ID
     * @param userId 用户ID（用于权限检查）
     * @param beforeMessageId 之前的消息ID
     * @param limit 限制数量
     * @return 消息列表
     */
    std::vector<ChatMessage> getGroupMessageHistory(const std::string& groupId,
                                                   const std::string& userId,
                                                   const std::string& beforeMessageId = "",
                                                   int limit = 50);

    /**
     * @brief 获取服务统计信息
     * @return 统计信息JSON
     */
    nlohmann::json getServiceStats() const;

private:
    /**
     * @brief 检查用户在群组中的角色
     * @param groupId 群组ID
     * @param userId 用户ID
     * @return 用户角色（如果不在群组中返回空）
     */
    std::optional<GroupRole> getUserRoleInGroup(const std::string& groupId, const std::string& userId);

    /**
     * @brief 检查操作权限
     * @param operatorRole 操作者角色
     * @param targetRole 目标用户角色
     * @param operation 操作类型
     * @return 是否有权限
     */
    bool checkOperationPermission(GroupRole operatorRole, GroupRole targetRole, const std::string& operation);

    /**
     * @brief 获取群组成员数量
     * @param groupId 群组ID
     * @return 成员数量
     */
    int getGroupMemberCount(const std::string& groupId);

    /**
     * @brief 创建群组相关数据库表
     * @return 是否成功
     */
    bool createGroupTables();

    /**
     * @brief 生成群组ID
     * @return 群组ID
     */
    std::string generateGroupId();

    /**
     * @brief 通知群组成员状态变更
     * @param groupId 群组ID
     * @param notification 通知内容
     * @param excludeUserId 排除的用户ID
     */
    void notifyGroupMembers(const std::string& groupId,
                           const nlohmann::json& notification,
                           const std::string& excludeUserId = "");

    /**
     * @brief 向查询结果中的成员投递通知消息
     * @param groupId 群组ID
     * @param result 成员查询结果
     * @param notification 通知内容
     */
    void deliverGroupNotifications(const std::string& groupId,
                                   const nlohmann::json& result,
                                   const nlohmann::json& notification);

    // 私有成员变量
    std::shared_ptr<base::IDatabaseService> databaseService_;
    std::shared_ptr<ChatMessageService> chatMessageService_;
    std::shared_ptr<ChatWebSocketHandler> webSocketHandler_;
    bool initialized_;
};

// 辅助函数
std::string groupRoleToString(GroupRole role);
GroupRole stringToGroupRole(const std::string& roleStr);
std::string groupOperationResultToString(GroupOperationResult result);

} // namespace chat
