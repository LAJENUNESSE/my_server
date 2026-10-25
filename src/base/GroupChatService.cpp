#include "GroupChatService.h"
#include "StructuredLogger.h"
#include "TraceContext.h"
#include <chrono>
#include <sstream>
#include <iomanip>
#include <random>
#include <algorithm>

namespace chat {

// 架构决策:
// 1. 理由: 实现完整的群组聊天管理功能，包括群组创建、成员管理、权限控制、消息分发等核心功能
// 2. 备选方案评估: 可以拆分为多个小的服务类，但会增加复杂性；当前设计保持内聚性同时提供完整功能
// 3. 上下文引用: 复用 ChatMessageService 的消息处理能力，ChatWebSocketHandler 的实时通信能力，DatabaseService 的数据持久化

// GroupInfo 实现
nlohmann::json GroupInfo::toJson() const {
    nlohmann::json json;
    json["groupId"] = groupId;
    json["groupName"] = groupName;
    json["description"] = description;
    json["ownerId"] = ownerId;
    json["createTime"] = createTime;
    json["maxMembers"] = maxMembers;
    json["isPublic"] = isPublic;
    json["settings"] = settings;
    return json;
}

GroupInfo GroupInfo::fromJson(const nlohmann::json& json) {
    GroupInfo info;
    info.groupId = json.value("groupId", "");
    info.groupName = json.value("groupName", "");
    info.description = json.value("description", "");
    info.ownerId = json.value("ownerId", "");
    info.createTime = json.value("createTime", "");
    info.maxMembers = json.value("maxMembers", 500);
    info.isPublic = json.value("isPublic", true);
    info.settings = json.value("settings", nlohmann::json::object());
    return info;
}

// GroupChatService实现
GroupChatService::GroupChatService(std::shared_ptr<base::IDatabaseService> dbService,
                                   std::shared_ptr<ChatMessageService> chatService,
                                   std::shared_ptr<ChatWebSocketHandler> wsHandler)
    : databaseService_(std::move(dbService))
    , chatMessageService_(std::move(chatService))
    , webSocketHandler_(std::move(wsHandler))
    , initialized_(false) {
    
    // 尽早验证依赖，快速失败
    if (!databaseService_) {
        throw std::invalid_argument("Database service cannot be null");
    }
    if (!chatMessageService_) {
        throw std::invalid_argument("Chat message service cannot be null");
    }
    if (!webSocketHandler_) {
        throw std::invalid_argument("WebSocket handler cannot be null");
    }
}

GroupChatService::~GroupChatService() = default;

bool GroupChatService::initialize() {
    if (initialized_) {
        return true;
    }

    LOG_INFO_JSON("Initializing GroupChatService", {
        {"component", "GroupChatService"},
        {"action", "initialize"}
    });

    if (!databaseService_ || !chatMessageService_ || !webSocketHandler_) {
        LOG_ERROR_JSON("Missing required dependencies", {
            {"component", "GroupChatService"},
            {"dbService", databaseService_ != nullptr},
            {"chatService", chatMessageService_ != nullptr},
            {"wsHandler", webSocketHandler_ != nullptr}
        });
        return false;
    }

    // 创建群组相关数据库表
    if (!createGroupTables()) {
        LOG_ERROR_JSON("Failed to create group tables", {
            {"component", "GroupChatService"}
        });
        return false;
    }

    initialized_ = true;
    
    LOG_INFO_JSON("GroupChatService initialized successfully", {
        {"component", "GroupChatService"},
        {"status", "initialized"}
    });

    return true;
}

std::string GroupChatService::createGroup(const std::string& ownerId,
                                         const std::string& groupName,
                                         const std::string& description,
                                         bool isPublic,
                                         int maxMembers) {
    base::TraceGuard guard(base::TraceIdGenerator::generateTraceId());

    if (groupName.empty() || ownerId.empty()) {
        LOG_WARN_JSON("Invalid group creation parameters", {
            {"component", "GroupChatService"},
            {"ownerId", ownerId},
            {"groupName", groupName}
        });
        return "";
    }

    std::string groupId = generateGroupId();
    
    try {
        // 获取当前时间
        auto now = std::chrono::system_clock::now();
        auto time_t = std::chrono::system_clock::to_time_t(now);
        std::stringstream ss;
        ss << std::put_time(std::gmtime(&time_t), "%Y-%m-%dT%H:%M:%SZ");
        std::string createTime = ss.str();

        // 创建群组
        nlohmann::json defaultSettings = {
            {"allowMemberInvite", true},
            {"muteAll", false},
            {"requireApproval", false}
        };
        
        // 使用参数化查询防止SQL注入
        std::string createGroupSql = "INSERT INTO chat_groups (group_id, group_name, description, owner_id, create_time, max_members, is_public, settings) VALUES ($1, $2, $3, $4, $5, $6, $7, $8)";
        std::vector<std::string> groupParams = {
            groupId,
            groupName,
            description,
            ownerId,
            createTime,
            std::to_string(maxMembers),
            isPublic ? "true" : "false",
            defaultSettings.dump()
        };
        
        int result = databaseService_->executeUpdate(createGroupSql, groupParams);

        if (result <= 0) {
            LOG_ERROR_JSON("Failed to create group in database", {
                {"component", "GroupChatService"},
                {"groupId", groupId},
                {"ownerId", ownerId}
            });
            return "";
        }

        // 添加群主为成员 - 使用参数化查询
        std::string addMemberSql = "INSERT INTO chat_group_members (group_id, user_id, role, join_time) VALUES ($1, $2, $3, $4)";
        std::vector<std::string> memberParams = {groupId, ownerId, "owner", createTime};
        
        databaseService_->executeUpdate(addMemberSql, memberParams);

        LOG_INFO_JSON("Group created successfully", {
            {"component", "GroupChatService"},
            {"groupId", groupId},
            {"groupName", groupName},
            {"ownerId", ownerId}
        });

        return groupId;

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Exception in createGroup", {
            {"component", "GroupChatService"},
            {"error", e.what()},
            {"groupId", groupId}
        });
        return "";
    }
}

GroupOperationResult GroupChatService::dissolveGroup(const std::string& groupId, const std::string& userId) {
    base::TraceGuard guard(base::TraceIdGenerator::generateTraceId());

    if (groupId.empty() || userId.empty()) {
        return GroupOperationResult::INVALID_PARAMETER;
    }

    try {
        // 检查用户是否是群主
        auto userRole = getUserRoleInGroup(groupId, userId);
        if (!userRole || userRole.value() != GroupRole::OWNER) {
            LOG_WARN_JSON("User not authorized to dissolve group", {
                {"component", "GroupChatService"},
                {"groupId", groupId},
                {"userId", userId}
            });
            return GroupOperationResult::PERMISSION_DENIED;
        }

        // 获取所有群组成员用于通知 - 使用参数化查询防止SQL注入
        std::string getMembersSql = "SELECT user_id FROM chat_group_members WHERE group_id = $1";
        auto membersResult = databaseService_->executeQuery(getMembersSql, std::vector<std::string>{groupId});
        
        std::vector<std::string> memberIds;
        if (!membersResult.empty()) {
            for (const auto& row : membersResult) {
                if (row.contains("user_id")) {
                    memberIds.push_back(row["user_id"].get<std::string>());
                }
            }
        }

        // 删除群组成员 - 使用参数化查询防止SQL注入
        std::string deleteMembersSql = "DELETE FROM chat_group_members WHERE group_id = $1";
        databaseService_->executeUpdate(deleteMembersSql, std::vector<std::string>{groupId});

        // 删除群组 - 使用参数化查询防止SQL注入
        std::string deleteGroupSql = "DELETE FROM chat_groups WHERE group_id = $1";
        int result = databaseService_->executeUpdate(deleteGroupSql, std::vector<std::string>{groupId});

        if (result > 0) {
            // 通知所有成员群组已解散
            nlohmann::json notification = {
                {"type", "group_dissolved"},
                {"groupId", groupId},
                {"message", "群组已被解散"}
            };
            
            for (const auto& memberId : memberIds) {
                ChatMessage dissolveMessage;
                dissolveMessage.content = "群组已被解散";
                dissolveMessage.type = ChatMessageType::SYSTEM;
                webSocketHandler_->sendMessageToUser(memberId, dissolveMessage);
            }

            LOG_INFO_JSON("Group dissolved successfully", {
                {"component", "GroupChatService"},
                {"groupId", groupId},
                {"operatorId", userId},
                {"memberCount", memberIds.size()}
            });

            return GroupOperationResult::SUCCESS;
        } else {
            return GroupOperationResult::GROUP_NOT_FOUND;
        }

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Exception in dissolveGroup", {
            {"component", "GroupChatService"},
            {"error", e.what()},
            {"groupId", groupId}
        });
        return GroupOperationResult::DATABASE_ERROR;
    }
}

GroupOperationResult GroupChatService::joinGroup(const std::string& groupId, const std::string& userId) {
    base::TraceGuard guard(base::TraceIdGenerator::generateTraceId());

    if (groupId.empty() || userId.empty()) {
        return GroupOperationResult::INVALID_PARAMETER;
    }

    try {
        // 检查群组是否存在
        auto groupInfo = getGroupInfo(groupId);
        if (!groupInfo) {
            return GroupOperationResult::GROUP_NOT_FOUND;
        }

        // 检查用户是否已在群组中
        auto userRole = getUserRoleInGroup(groupId, userId);
        if (userRole) {
            return GroupOperationResult::USER_ALREADY_IN_GROUP;
        }

        // 检查群组是否已满
        int currentMemberCount = getGroupMemberCount(groupId);
        if (currentMemberCount >= groupInfo->maxMembers) {
            return GroupOperationResult::GROUP_FULL;
        }

        // 添加用户到群组
        auto now = std::chrono::system_clock::now();
        auto time_t = std::chrono::system_clock::to_time_t(now);
        std::stringstream ss;
        ss << std::put_time(std::gmtime(&time_t), "%Y-%m-%dT%H:%M:%SZ");
        std::string joinTime = ss.str();

        // 使用参数化查询防止SQL注入
        std::string sql = "INSERT INTO chat_group_members (group_id, user_id, role, join_time) VALUES ($1, $2, $3, $4)";
        std::vector<std::string> params = {groupId, userId, "member", joinTime};
        
        int result = databaseService_->executeUpdate(sql, params);

        if (result <= 0) {
            LOG_ERROR_JSON("Failed to add user to group", {
                {"component", "GroupChatService"},
                {"groupId", groupId},
                {"userId", userId}
            });
            return GroupOperationResult::DATABASE_ERROR;
        }

        // 通知群组成员新用户加入
        nlohmann::json notification = {
            {"type", "member_joined"},
            {"groupId", groupId},
            {"userId", userId},
            {"message", "新成员加入群组"}
        };
        
        notifyGroupMembers(groupId, notification, userId);

        LOG_INFO_JSON("User joined group successfully", {
            {"component", "GroupChatService"},
            {"groupId", groupId},
            {"userId", userId}
        });

        return GroupOperationResult::SUCCESS;

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Exception in joinGroup", {
            {"component", "GroupChatService"},
            {"error", e.what()},
            {"groupId", groupId}
        });
        return GroupOperationResult::DATABASE_ERROR;
    }
}

MessageSendResult GroupChatService::sendGroupMessage(const std::string& groupId,
                                                    const std::string& senderId,
                                                    const std::string& content,
                                                    ChatMessageType messageType) {
    base::TraceGuard guard(base::TraceIdGenerator::generateTraceId());

    if (groupId.empty() || senderId.empty() || content.empty()) {
        return MessageSendResult::INVALID_MESSAGE;
    }

    try {
        // 检查发送者是否在群组中
        auto senderRole = getUserRoleInGroup(groupId, senderId);
        if (!senderRole) {
            LOG_WARN_JSON("Sender not in group", {
                {"component", "GroupChatService"},
                {"groupId", groupId},
                {"senderId", senderId}
            });
            return MessageSendResult::PERMISSION_DENIED;
        }

        // 创建消息对象
        nlohmann::json message = {
            {"type", "group_message"},
            {"groupId", groupId},
            {"senderId", senderId},
            {"content", content},
            {"messageType", static_cast<int>(messageType)},
            {"timestamp", std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count()}
        };

        // 获取群组成员并分发消息 - 使用参数化查询防止SQL注入
        std::string membersSql = "SELECT user_id FROM chat_group_members WHERE group_id = $1 AND user_id != $2";

        auto result = databaseService_->executeQuery(membersSql, std::vector<std::string>{groupId, senderId});
        std::vector<std::string> memberIds;
        
        if (!result.empty()) {
            for (const auto& row : result) {
                if (row.contains("user_id")) {
                    std::string memberId = row["user_id"].get<std::string>();
                    if (!memberId.empty()) {
                        memberIds.push_back(memberId);
                    }
                }
            }
        }

        if (!webSocketHandler_) {
            LOG_ERROR_JSON("WebSocket handler unavailable", {
                {"component", "GroupChatService"},
                {"groupId", groupId},
                {"senderId", senderId}
            });
            return MessageSendResult::WEBSOCKET_ERROR;
        }

        auto now = std::chrono::system_clock::now();
        auto timestampMillis = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
        auto timeT = std::chrono::system_clock::to_time_t(now);
        std::stringstream tsStream;
        tsStream << std::put_time(std::gmtime(&timeT), "%Y-%m-%dT%H:%M:%SZ");
        std::string isoTimestamp = tsStream.str();

        nlohmann::json baseMetadata = {
            {"groupId", groupId},
            {"room", groupId},
            {"scope", "group"},
            {"senderId", senderId},
            {"messageType", static_cast<int>(messageType)},
            {"raw", message}
        };

        int successCount = 0;
        for (const auto& memberId : memberIds) {
            try {
                if (memberId.empty()) {
                    continue;
                }

                ChatMessage groupMessage;
                groupMessage.messageId = groupId + "_" + std::to_string(timestampMillis) + "_" + memberId;
                groupMessage.senderId = senderId;
                groupMessage.receiverId = memberId;
                groupMessage.conversationId = groupId;
                groupMessage.type = messageType;
                groupMessage.content = content;
                groupMessage.timestamp = isoTimestamp;

                auto metadata = baseMetadata;
                metadata["receiverId"] = memberId;
                metadata["deliveredAt"] = timestampMillis;
                metadata["deliveredAtIso"] = isoTimestamp;
                groupMessage.metadata = metadata;

                bool delivered = false;
                MessageSendResult sendResult = MessageSendResult::WEBSOCKET_ERROR;
                if (chatMessageService_) {
                    sendResult = chatMessageService_->sendMessage(groupMessage);
                    delivered = (sendResult == MessageSendResult::SUCCESS);
                    if (!delivered) {
                        LOG_WARN_JSON("Group message persistence/send failed, falling back to direct delivery", {
                            {"component", "GroupChatService"},
                            {"groupId", groupId},
                            {"memberId", memberId},
                            {"sendResult", messageResultToString(sendResult)}
                        });
                        delivered = webSocketHandler_->sendMessageToUser(memberId, groupMessage);
                    }
                } else {
                    delivered = webSocketHandler_->sendMessageToUser(memberId, groupMessage);
                }

                if (delivered) {
                    successCount++;
                } else {
                    LOG_WARN_JSON("Failed to deliver group message", {
                        {"component", "GroupChatService"},
                        {"groupId", groupId},
                        {"memberId", memberId}
                    });
                }
            } catch (const std::exception& e) {
                LOG_WARN_JSON("Failed to send message to member", {
                    {"component", "GroupChatService"},
                    {"groupId", groupId},
                    {"memberId", memberId},
                    {"error", e.what()}
                });
            }
        }

        LOG_INFO_JSON("Group message sent", {
            {"component", "GroupChatService"},
            {"groupId", groupId},
            {"senderId", senderId},
            {"totalMembers", memberIds.size()},
            {"successCount", successCount}
        });

        // 群内没有其他成员属于正常情况（消息已持久化）；仅当有成员但全部投递失败才视为发送失败
        if (!memberIds.empty() && successCount == 0) {
            return MessageSendResult::WEBSOCKET_ERROR;
        }

        return MessageSendResult::SUCCESS;

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Exception in sendGroupMessage", {
            {"component", "GroupChatService"},
            {"error", e.what()},
            {"groupId", groupId}
        });
        return MessageSendResult::WEBSOCKET_ERROR;
    }
}

std::vector<GroupInfo> GroupChatService::getUserGroups(const std::string& userId) {
    base::TraceGuard guard(base::TraceIdGenerator::generateTraceId());

    std::vector<GroupInfo> groups;
    
    if (userId.empty()) {
        return groups;
    }

    try {
        // 使用参数化查询防止SQL注入
        std::string sql = R"(
            SELECT g.group_id, g.group_name, g.description, g.owner_id, g.create_time,
                   g.max_members, g.is_public, g.settings, gm.role
            FROM chat_groups g
            INNER JOIN chat_group_members gm ON g.group_id = gm.group_id
            WHERE gm.user_id = $1
            ORDER BY g.create_time DESC
        )";

        auto result = databaseService_->executeQuery(sql, std::vector<std::string>{userId});
        if (!result.empty()) {
            for (const auto& row : result) {
                GroupInfo info;
                info.groupId = row.value("group_id", "");
                info.groupName = row.value("group_name", "");
                info.description = row.value("description", "");
                info.ownerId = row.value("owner_id", "");
                info.createTime = row.value("create_time", "");
                info.maxMembers = row.value("max_members", 500);
                info.isPublic = row.value("is_public", true);
                
                if (row.contains("settings") && row["settings"].is_string()) {
                    try {
                        info.settings = nlohmann::json::parse(row["settings"].get<std::string>());
                    } catch (...) {
                        info.settings = nlohmann::json::object();
                    }
                } else {
                    info.settings = nlohmann::json::object();
                }
                
                groups.push_back(info);
            }
        }

        LOG_DEBUG_JSON("Retrieved user groups", {
            {"component", "GroupChatService"},
            {"userId", userId},
            {"groupCount", groups.size()}
        });

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Exception in getUserGroups", {
            {"component", "GroupChatService"},
            {"error", e.what()},
            {"userId", userId}
        });
    }

    return groups;
}

GroupOperationResult GroupChatService::leaveGroup(const std::string& groupId, const std::string& userId) {
    base::TraceGuard guard(base::TraceIdGenerator::generateTraceId());

    if (groupId.empty() || userId.empty()) {
        return GroupOperationResult::INVALID_PARAMETER;
    }

    try {
        // 检查用户是否在群组中
        auto userRole = getUserRoleInGroup(groupId, userId);
        if (!userRole) {
            return GroupOperationResult::USER_NOT_IN_GROUP;
        }

        // 群主不能离开群组，只能解散
        if (userRole.value() == GroupRole::OWNER) {
            LOG_WARN_JSON("Owner cannot leave group, must dissolve instead", {
                {"component", "GroupChatService"},
                {"groupId", groupId},
                {"userId", userId}
            });
            return GroupOperationResult::PERMISSION_DENIED;
        }

        // 从群组中移除用户 - 使用参数化查询防止SQL注入
        std::string sql = "DELETE FROM chat_group_members WHERE group_id = $1 AND user_id = $2";

        int result = databaseService_->executeUpdate(sql, std::vector<std::string>{groupId, userId});

        if (result > 0) {
            // 通知群组成员用户离开
            nlohmann::json notification = {
                {"type", "member_left"},
                {"groupId", groupId},
                {"userId", userId},
                {"message", "成员离开了群组"}
            };
            
            notifyGroupMembers(groupId, notification, userId);

            LOG_INFO_JSON("User left group successfully", {
                {"component", "GroupChatService"},
                {"groupId", groupId},
                {"userId", userId}
            });

            return GroupOperationResult::SUCCESS;
        } else {
            return GroupOperationResult::DATABASE_ERROR;
        }

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Exception in leaveGroup", {
            {"component", "GroupChatService"},
            {"error", e.what()},
            {"groupId", groupId}
        });
        return GroupOperationResult::DATABASE_ERROR;
    }
}

std::optional<GroupInfo> GroupChatService::getGroupInfo(const std::string& groupId) {
    base::TraceGuard guard(base::TraceIdGenerator::generateTraceId());

    if (groupId.empty()) {
        return std::nullopt;
    }

    try {
        // 使用参数化查询防止SQL注入
        std::string sql = "SELECT * FROM chat_groups WHERE group_id = $1";

        auto result = databaseService_->executeQuery(sql, std::vector<std::string>{groupId});
        if (!result.empty() && !result[0].empty()) {
            const auto& row = result[0];
            GroupInfo info;
            info.groupId = row.value("group_id", "");
            info.groupName = row.value("group_name", "");
            info.description = row.value("description", "");
            info.ownerId = row.value("owner_id", "");
            info.createTime = row.value("create_time", "");
            info.maxMembers = row.value("max_members", 500);
            info.isPublic = row.value("is_public", true);
            
            if (row.contains("settings") && row["settings"].is_string()) {
                try {
                    info.settings = nlohmann::json::parse(row["settings"].get<std::string>());
                } catch (...) {
                    info.settings = nlohmann::json::object();
                }
            } else {
                info.settings = nlohmann::json::object();
            }
            
            return info;
        }

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Exception in getGroupInfo", {
            {"component", "GroupChatService"},
            {"error", e.what()},
            {"groupId", groupId}
        });
    }

    return std::nullopt;
}

std::vector<GroupMember> GroupChatService::getGroupMembers(const std::string& groupId, const std::string& userId) {
    base::TraceGuard guard(base::TraceIdGenerator::generateTraceId());

    std::vector<GroupMember> members;
    
    if (groupId.empty() || userId.empty()) {
        return members;
    }

    try {
        // 检查用户是否有权限查看成员列表
        auto userRole = getUserRoleInGroup(groupId, userId);
        if (!userRole) {
            LOG_WARN_JSON("User not authorized to view group members", {
                {"component", "GroupChatService"},
                {"groupId", groupId},
                {"userId", userId}
            });
            return members;
        }

        // 使用参数化查询防止SQL注入
        std::string sql = "SELECT gm.user_id, gm.role, gm.join_time FROM chat_group_members gm WHERE gm.group_id = $1 ORDER BY gm.join_time ASC";

        auto result = databaseService_->executeQuery(sql, std::vector<std::string>{groupId});
        if (!result.empty()) {
            for (const auto& row : result) {
                GroupMember member;
                member.userId = row.value("user_id", "");
                member.role = stringToGroupRole(row.value("role", "member"));
                member.joinTime = row.value("join_time", "");
                members.push_back(member);
            }
        }

        LOG_DEBUG_JSON("Retrieved group members", {
            {"component", "GroupChatService"},
            {"groupId", groupId},
            {"memberCount", members.size()}
        });

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Exception in getGroupMembers", {
            {"component", "GroupChatService"},
            {"error", e.what()},
            {"groupId", groupId}
        });
    }

    return members;
}

std::vector<GroupInfo> GroupChatService::searchPublicGroups(const std::string& keyword, int limit) {
    base::TraceGuard guard(base::TraceIdGenerator::generateTraceId());

    std::vector<GroupInfo> groups;
    
    if (keyword.empty() || limit <= 0) {
        return groups;
    }

    try {
        // 使用参数化查询防止SQL注入（LIKE 通配符保留在参数值内）
        std::string likePattern = "%" + keyword + "%";
        std::string sql = "SELECT * FROM chat_groups WHERE is_public = true AND (group_name LIKE $1 OR description LIKE $2) ORDER BY create_time DESC LIMIT " + std::to_string(limit);

        auto result = databaseService_->executeQuery(sql, std::vector<std::string>{likePattern, likePattern});
        if (!result.empty()) {
            for (const auto& row : result) {
                GroupInfo info;
                info.groupId = row.value("group_id", "");
                info.groupName = row.value("group_name", "");
                info.description = row.value("description", "");
                info.ownerId = row.value("owner_id", "");
                info.createTime = row.value("create_time", "");
                info.maxMembers = row.value("max_members", 500);
                info.isPublic = row.value("is_public", true);
                
                if (row.contains("settings") && row["settings"].is_string()) {
                    try {
                        info.settings = nlohmann::json::parse(row["settings"].get<std::string>());
                    } catch (...) {
                        info.settings = nlohmann::json::object();
                    }
                } else {
                    info.settings = nlohmann::json::object();
                }
                
                groups.push_back(info);
            }
        }

        LOG_DEBUG_JSON("Searched public groups", {
            {"component", "GroupChatService"},
            {"keyword", keyword},
            {"limit", limit},
            {"resultCount", groups.size()}
        });

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Exception in searchPublicGroups", {
            {"component", "GroupChatService"},
            {"error", e.what()},
            {"keyword", keyword}
        });
    }

    return groups;
}

GroupOperationResult GroupChatService::kickMember(const std::string& groupId, 
                                                 const std::string& targetUserId,
                                                 const std::string& operatorId) {
    base::TraceGuard guard(base::TraceIdGenerator::generateTraceId());

    if (groupId.empty() || targetUserId.empty() || operatorId.empty()) {
        return GroupOperationResult::INVALID_PARAMETER;
    }

    try {
        // 检查操作者权限
        auto operatorRole = getUserRoleInGroup(groupId, operatorId);
        if (!operatorRole) {
            return GroupOperationResult::USER_NOT_IN_GROUP;
        }

        // 检查目标用户是否在群组中
        auto targetRole = getUserRoleInGroup(groupId, targetUserId);
        if (!targetRole) {
            return GroupOperationResult::USER_NOT_IN_GROUP;
        }

        // 检查操作权限
        if (!checkOperationPermission(operatorRole.value(), targetRole.value(), "kick")) {
            return GroupOperationResult::PERMISSION_DENIED;
        }

        // 执行踢出操作 - 使用参数化查询防止SQL注入
        std::string sql = "DELETE FROM chat_group_members WHERE group_id = $1 AND user_id = $2";

        int result = databaseService_->executeUpdate(sql, std::vector<std::string>{groupId, targetUserId});

        if (result > 0) {
            // 通知被踢出的用户
            ChatMessage kickMessage;
            kickMessage.content = "您已被移出群组";
            kickMessage.type = ChatMessageType::SYSTEM;
            webSocketHandler_->sendMessageToUser(targetUserId, kickMessage);

            // 通知其他群组成员
            nlohmann::json notification = {
                {"type", "member_kicked"},
                {"groupId", groupId},
                {"targetUserId", targetUserId},
                {"operatorId", operatorId},
                {"message", "成员被移出群组"}
            };
            
            notifyGroupMembers(groupId, notification, targetUserId);

            LOG_INFO_JSON("Member kicked from group", {
                {"component", "GroupChatService"},
                {"groupId", groupId},
                {"targetUserId", targetUserId},
                {"operatorId", operatorId}
            });

            return GroupOperationResult::SUCCESS;
        } else {
            return GroupOperationResult::DATABASE_ERROR;
        }

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Exception in kickMember", {
            {"component", "GroupChatService"},
            {"error", e.what()},
            {"groupId", groupId}
        });
        return GroupOperationResult::DATABASE_ERROR;
    }
}

GroupOperationResult GroupChatService::setMemberRole(const std::string& groupId,
                                                    const std::string& targetUserId,
                                                    GroupRole newRole,
                                                    const std::string& operatorId) {
    base::TraceGuard guard(base::TraceIdGenerator::generateTraceId());

    if (groupId.empty() || targetUserId.empty() || operatorId.empty()) {
        return GroupOperationResult::INVALID_PARAMETER;
    }

    try {
        // 检查操作者权限
        auto operatorRole = getUserRoleInGroup(groupId, operatorId);
        if (!operatorRole) {
            return GroupOperationResult::USER_NOT_IN_GROUP;
        }

        // 检查目标用户是否在群组中
        auto targetRole = getUserRoleInGroup(groupId, targetUserId);
        if (!targetRole) {
            return GroupOperationResult::USER_NOT_IN_GROUP;
        }

        // 检查操作权限
        if (!checkOperationPermission(operatorRole.value(), targetRole.value(), "setRole")) {
            return GroupOperationResult::PERMISSION_DENIED;
        }

        // 不能设置为Owner角色
        if (newRole == GroupRole::OWNER) {
            return GroupOperationResult::PERMISSION_DENIED;
        }

        // 更新用户角色 - 使用参数化查询防止SQL注入
        std::string sql = "UPDATE chat_group_members SET role = $1 WHERE group_id = $2 AND user_id = $3";

        int result = databaseService_->executeUpdate(sql, std::vector<std::string>{groupRoleToString(newRole), groupId, targetUserId});

        if (result > 0) {
            // 通知群组成员角色变更
            nlohmann::json notification = {
                {"type", "role_changed"},
                {"groupId", groupId},
                {"targetUserId", targetUserId},
                {"newRole", groupRoleToString(newRole)},
                {"operatorId", operatorId},
                {"message", "成员角色已更新"}
            };
            
            notifyGroupMembers(groupId, notification);

            LOG_INFO_JSON("Member role updated", {
                {"component", "GroupChatService"},
                {"groupId", groupId},
                {"targetUserId", targetUserId},
                {"newRole", groupRoleToString(newRole)},
                {"operatorId", operatorId}
            });

            return GroupOperationResult::SUCCESS;
        } else {
            return GroupOperationResult::DATABASE_ERROR;
        }

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Exception in setMemberRole", {
            {"component", "GroupChatService"},
            {"error", e.what()},
            {"groupId", groupId}
        });
        return GroupOperationResult::DATABASE_ERROR;
    }
}

std::vector<ChatMessage> GroupChatService::getGroupMessageHistory(const std::string& groupId,
                                                                 const std::string& userId,
                                                                 const std::string& beforeMessageId,
                                                                 int limit) {
    base::TraceGuard guard(base::TraceIdGenerator::generateTraceId());

    std::vector<ChatMessage> messages;
    
    if (groupId.empty() || userId.empty() || limit <= 0) {
        return messages;
    }

    try {
        // 检查用户是否有权限查看消息历史
        auto userRole = getUserRoleInGroup(groupId, userId);
        if (!userRole) {
            LOG_WARN_JSON("User not authorized to view group message history", {
                {"component", "GroupChatService"},
                {"groupId", groupId},
                {"userId", userId}
            });
            return messages;
        }

        // 构建查询SQL - 使用参数化查询防止SQL注入
        std::string sql = "SELECT * FROM chat_messages WHERE group_id = $1";
        std::vector<std::string> params = {groupId};

        if (!beforeMessageId.empty()) {
            sql += " AND message_id < $2";
            params.push_back(beforeMessageId);
        }

        sql += " ORDER BY timestamp DESC LIMIT " + std::to_string(limit);

        auto result = databaseService_->executeQuery(sql, params);
        if (!result.empty()) {
            for (const auto& row : result) {
                ChatMessage message;
                message.messageId = row.value("message_id", "");
                message.senderId = row.value("sender_id", "");
                message.receiverId = row.value("receiver_id", "");
                message.conversationId = row.value("group_id", "");
                message.content = row.value("content", "");
                message.type = static_cast<ChatMessageType>(row.value("message_type", 0));
                message.timestamp = row.value("timestamp", "");
                messages.push_back(message);
            }
        }

        // 反转顺序，使最旧的消息在前
        std::reverse(messages.begin(), messages.end());

        LOG_DEBUG_JSON("Retrieved group message history", {
            {"component", "GroupChatService"},
            {"groupId", groupId},
            {"userId", userId},
            {"messageCount", messages.size()}
        });

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Exception in getGroupMessageHistory", {
            {"component", "GroupChatService"},
            {"error", e.what()},
            {"groupId", groupId}
        });
    }

    return messages;
}

nlohmann::json GroupChatService::getServiceStats() const {
    nlohmann::json stats;
    
    try {
        // 获取群组总数
        auto groupCountResult = databaseService_->executeQuery("SELECT COUNT(*) as count FROM chat_groups");
        if (!groupCountResult.empty() && !groupCountResult[0].empty()) {
            stats["totalGroups"] = groupCountResult[0].value("count", 0);
        }

        // 获取群组成员总数
        auto memberCountResult = databaseService_->executeQuery("SELECT COUNT(*) as count FROM chat_group_members");
        if (!memberCountResult.empty() && !memberCountResult[0].empty()) {
            stats["totalGroupMembers"] = memberCountResult[0].value("count", 0);
        }

        // 获取今日创建的群组数
        auto todayGroupsResult = databaseService_->executeQuery(
            "SELECT COUNT(*) as count FROM chat_groups WHERE DATE(create_time) = CURRENT_DATE"
        );
        if (!todayGroupsResult.empty() && !todayGroupsResult[0].empty()) {
            stats["todayGroups"] = todayGroupsResult[0].value("count", 0);
        }

        stats["initialized"] = initialized_;

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Exception in getServiceStats", {
            {"component", "GroupChatService"},
            {"error", e.what()}
        });
        stats["error"] = e.what();
    }

    return stats;
}

std::optional<GroupRole> GroupChatService::getUserRoleInGroup(const std::string& groupId, const std::string& userId) {
    if (groupId.empty() || userId.empty()) {
        return std::nullopt;
    }

    try {
        // 使用参数化查询防止SQL注入
        std::string sql = "SELECT role FROM chat_group_members WHERE group_id = $1 AND user_id = $2";

        auto result = databaseService_->executeQuery(sql, std::vector<std::string>{groupId, userId});
        if (!result.empty() && !result[0].empty()) {
            std::string roleStr = result[0].value("role", "");
            if (!roleStr.empty()) {
                return stringToGroupRole(roleStr);
            }
        }

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Exception in getUserRoleInGroup", {
            {"component", "GroupChatService"},
            {"error", e.what()},
            {"groupId", groupId},
            {"userId", userId}
        });
    }

    return std::nullopt;
}

bool GroupChatService::checkOperationPermission(GroupRole operatorRole, GroupRole targetRole, const std::string& operation) {
    // Owner 可以对所有人执行操作
    if (operatorRole == GroupRole::OWNER) {
        return true;
    }

    // Admin 可以对 Member 执行操作，但不能对 Owner 或其他 Admin 执行操作
    if (operatorRole == GroupRole::ADMIN) {
        return targetRole == GroupRole::MEMBER;
    }

    // Member 不能执行管理操作
    return false;
}

int GroupChatService::getGroupMemberCount(const std::string& groupId) {
    if (groupId.empty()) {
        return 0;
    }

    try {
        // 使用参数化查询防止SQL注入
        std::string sql = "SELECT COUNT(*) as count FROM chat_group_members WHERE group_id = $1";

        auto result = databaseService_->executeQuery(sql, std::vector<std::string>{groupId});
        if (!result.empty() && !result[0].empty()) {
            return result[0].value("count", 0);
        }

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Exception in getGroupMemberCount", {
            {"component", "GroupChatService"},
            {"error", e.what()},
            {"groupId", groupId}
        });
    }

    return 0;
}

bool GroupChatService::createGroupTables() {
    try {
        // 创建群组表
        std::string createGroupsTable = R"(
            CREATE TABLE IF NOT EXISTS chat_groups (
                group_id VARCHAR(255) PRIMARY KEY,
                group_name VARCHAR(255) NOT NULL,
                description TEXT,
                owner_id VARCHAR(255) NOT NULL,
                create_time TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
                max_members INTEGER DEFAULT 500,
                is_public BOOLEAN DEFAULT true,
                settings TEXT
            )
        )";

        // 创建群组成员表
        std::string createMembersTable = R"(
            CREATE TABLE IF NOT EXISTS chat_group_members (
                group_id VARCHAR(255),
                user_id VARCHAR(255),
                role VARCHAR(50) DEFAULT 'member',
                join_time TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
                PRIMARY KEY (group_id, user_id),
                FOREIGN KEY (group_id) REFERENCES chat_groups(group_id) ON DELETE CASCADE
            )
        )";

        // 创建群组消息表（扩展现有消息表）
        std::string createMessagesTable = R"(
            CREATE TABLE IF NOT EXISTS chat_messages (
                message_id VARCHAR(255) PRIMARY KEY,
                sender_id VARCHAR(255) NOT NULL,
                receiver_id VARCHAR(255),
                group_id VARCHAR(255),
                content TEXT NOT NULL,
                message_type INTEGER DEFAULT 0,
                timestamp BIGINT NOT NULL,
                status INTEGER DEFAULT 0
            )
        )";

        databaseService_->executeUpdate(createGroupsTable);
        databaseService_->executeUpdate(createMembersTable);
        databaseService_->executeUpdate(createMessagesTable);

        LOG_INFO_JSON("Group tables created successfully", {
            {"component", "GroupChatService"}
        });

        return true;

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Exception in createGroupTables", {
            {"component", "GroupChatService"},
            {"error", e.what()}
        });
        return false;
    }
}

std::string GroupChatService::generateGroupId() {
    // 生成唯一的群组ID
    auto now = std::chrono::system_clock::now();
    auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
    
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(1000, 9999);
    
    return "group_" + std::to_string(timestamp) + "_" + std::to_string(dis(gen));
}

void GroupChatService::notifyGroupMembers(const std::string& groupId, 
                                         const nlohmann::json& notification,
                                         const std::string& excludeUserId) {
    try {
        // 使用参数化查询防止SQL注入
        if (!excludeUserId.empty()) {
            std::string sql = "SELECT user_id FROM chat_group_members WHERE group_id = $1 AND user_id != $2";
            auto result = databaseService_->executeQuery(sql, std::vector<std::string>{groupId, excludeUserId});
            deliverGroupNotifications(groupId, result, notification);
        } else {
            std::string sql = "SELECT user_id FROM chat_group_members WHERE group_id = $1";
            auto result = databaseService_->executeQuery(sql, std::vector<std::string>{groupId});
            deliverGroupNotifications(groupId, result, notification);
        }

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Exception in notifyGroupMembers", {
            {"component", "GroupChatService"},
            {"error", e.what()},
            {"groupId", groupId}
        });
    }
}

void GroupChatService::deliverGroupNotifications(const std::string& groupId,
                                                 const nlohmann::json& result,
                                                 const nlohmann::json& notification) {
    if (result.empty()) {
        return;
    }

    for (const auto& row : result) {
        if (row.contains("user_id")) {
            std::string userId = row["user_id"].get<std::string>();
            if (!userId.empty()) {
                try {
                    ChatMessage notifyMessage;
                    notifyMessage.content = notification.dump();
                    notifyMessage.type = ChatMessageType::SYSTEM;
                    webSocketHandler_->sendMessageToUser(userId, notifyMessage);
                } catch (const std::exception& e) {
                    LOG_WARN_JSON("Failed to notify group member", {
                        {"component", "GroupChatService"},
                        {"groupId", groupId},
                        {"userId", userId},
                        {"error", e.what()}
                    });
                }
            }
        }
    }
}

// 辅助函数实现
std::string groupRoleToString(GroupRole role) {
    switch (role) {
        case GroupRole::OWNER: return "owner";
        case GroupRole::ADMIN: return "admin";
        case GroupRole::MEMBER: return "member";
        default: return "member";
    }
}

GroupRole stringToGroupRole(const std::string& roleStr) {
    if (roleStr == "owner") return GroupRole::OWNER;
    if (roleStr == "admin") return GroupRole::ADMIN;
    return GroupRole::MEMBER;
}

std::string groupOperationResultToString(GroupOperationResult result) {
    switch (result) {
        case GroupOperationResult::SUCCESS: return "SUCCESS";
        case GroupOperationResult::GROUP_NOT_FOUND: return "GROUP_NOT_FOUND";
        case GroupOperationResult::PERMISSION_DENIED: return "PERMISSION_DENIED";
        case GroupOperationResult::USER_NOT_IN_GROUP: return "USER_NOT_IN_GROUP";
        case GroupOperationResult::USER_ALREADY_IN_GROUP: return "USER_ALREADY_IN_GROUP";
        case GroupOperationResult::GROUP_FULL: return "GROUP_FULL";
        case GroupOperationResult::INVALID_PARAMETER: return "INVALID_PARAMETER";
        case GroupOperationResult::DATABASE_ERROR: return "DATABASE_ERROR";
        default: return "UNKNOWN";
    }
}

} // namespace chat
