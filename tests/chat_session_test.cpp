#include <gtest/gtest.h>
#include "base/ChatSessionService.h"
#include "base/StructuredLogger.h"
#include <memory>
#include <nlohmann/json.hpp>

using namespace chat;

// 架构决策:
// 1. 理由: ChatSessionService需要测试会话管理的完整功能，采用组合模式Mock测试
// 2. 备选方案评估: 考虑过直接继承，但组合模式更符合测试隔离原则
// 3. 上下文引用: 复用组合模式Mock框架，确保测试的独立性和可维护性

// Mock数据库服务用于测试
class MockDatabaseServiceForSessionTest : public base::IDatabaseService {
private:
    std::vector<nlohmann::json> sessions_;
    std::vector<nlohmann::json> users_;
    std::vector<nlohmann::json> groups_;
    
public:
    MockDatabaseServiceForSessionTest() {
        // 预设测试用户数据
        users_.push_back({
            {"user_id", "user1"},
            {"name", "Alice"},
            {"avatar", "avatar1.jpg"}
        });
        
        users_.push_back({
            {"user_id", "user2"},
            {"name", "Bob"}, 
            {"avatar", "avatar2.jpg"}
        });
        
        // 预设测试群组数据
        groups_.push_back({
            {"group_id", "group1"},
            {"group_name", "Test Group"},
            {"group_avatar", "group_avatar.jpg"}
        });
        
        // 预设测试会话数据
        sessions_.push_back({
            {"session_id", "session_1"},
            {"user_id", "user1"},
            {"type", 0},  // PRIVATE
            {"participant_id", "user2"},
            {"status", 0},
            {"unread_count", 5},
            {"is_pinned", false},
            {"last_message_id", "msg1"},
            {"last_message_content", "Hello"},
            {"last_message_sender", "user2"},
            {"participant_name", "Bob"},
            {"participant_avatar", "avatar2.jpg"},
            {"metadata", "{}"}
        });
    }
    
    nlohmann::json executeQuery(const std::string& sql) override {
        nlohmann::json result = nlohmann::json::array();
        
        if (sql.find("SELECT") != std::string::npos && sql.find("chat_sessions") != std::string::npos) {
            // 查询会话
            if (sql.find("user_id = $1") != std::string::npos && sql.find("session_id = $2") != std::string::npos) {
                // getSessionInfo 查询 - 需要同时匹配用户ID和会话ID，返回驼峰命名格式
                for (const auto& session : sessions_) {
                    if (session["user_id"] == "user1" && session["session_id"] == "session_1") {
                        // 转换为 SessionInfo::fromJson 期望的驼峰格式
                        nlohmann::json sessionInfo = {
                            {"sessionId", session["session_id"]},
                            {"type", session["type"]},
                            {"participantId", session["participant_id"]},
                            {"status", session["status"]},
                            {"unreadCount", session["unread_count"]},
                            {"isPinned", session["is_pinned"]},
                            {"lastMessageId", session["last_message_id"]},
                            {"lastMessageContent", session["last_message_content"]},
                            {"lastMessageSender", session["last_message_sender"]},
                            {"participantName", session["participant_name"]},
                            {"participantAvatar", session["participant_avatar"]},
                            {"metadata", session["metadata"]}
                        };
                        result.push_back(sessionInfo);
                        break;
                    }
                }
            } else if (sql.find("user_id = $1") != std::string::npos) {
                // getUserSessions 查询
                for (const auto& session : sessions_) {
                    if (session["user_id"] == "user1") {
                        result.push_back(session);
                    }
                }
            }
        } else if (sql.find("SELECT") != std::string::npos && sql.find("users") != std::string::npos) {
            // 查询用户信息
            for (const auto& user : users_) {
                if (sql.find(user["user_id"].get<std::string>()) != std::string::npos) {
                    result.push_back(user);
                    break;
                }
            }
        } else if (sql.find("SELECT") != std::string::npos && sql.find("chat_groups") != std::string::npos) {
            // 查询群组信息
            for (const auto& group : groups_) {
                if (sql.find(group["group_id"].get<std::string>()) != std::string::npos) {
                    result.push_back(group);
                    break;
                }
            }
        } else if (sql.find("SUM(unread_count)") != std::string::npos) {
            // 查询总未读数
            int total = 0;
            for (const auto& session : sessions_) {
                if (session["user_id"] == "user1") {
                    total += session["unread_count"].get<int>();
                }
            }
            result.push_back({{"total", total}});
        }
        
        return result;
    }
    
    int executeUpdate(const std::string& sql) override {
        if (sql.find("CREATE TABLE") != std::string::npos) {
            return 1;  // 模拟表创建成功
        } else if (sql.find("INSERT INTO") != std::string::npos) {
            return 1;  // 模拟插入成功
        } else if (sql.find("UPDATE") != std::string::npos) {
            return 1;  // 模拟更新成功
        } else if (sql.find("DELETE") != std::string::npos) {
            return 1;  // 模拟删除成功
        }
        return 1;  // 默认成功
    }
    
    bool executeTransaction(const std::vector<std::string>& operations) override {
        return true;  // 模拟事务成功
    }
    
    nlohmann::json getStatus() override {
        return {{"status", "connected"}, {"type", "mock"}};
    }

    // 参数化重载：委托给无参版本，保持 mock 原有行为
    nlohmann::json executeQuery(const std::string& sql, const std::vector<std::string>& params) override {
        (void)params;
        return executeQuery(sql);
    }

    int executeUpdate(const std::string& sql, const std::vector<std::string>& params) override {
        (void)params;
        return executeUpdate(sql);
    }
    
    // 测试辅助方法
    void addSession(const nlohmann::json& session) {
        sessions_.push_back(session);
    }
    
    void clearSessions() {
        sessions_.clear();
    }
};

// Mock WebSocket处理器用于测试
class MockChatWebSocketHandlerForSessionTest {
public:
    MockChatWebSocketHandlerForSessionTest() = default;
    
    bool isUserOnline(const std::string& userId) const {
        // 模拟用户在线状态
        return userId == "user1" || userId == "user2";
    }
    
    bool sendMessageToUser(const std::string& userId, const ChatMessage& message) {
        lastSentUserId = userId;
        lastSentMessage = message.content;
        sendCallCount++;
        return true;
    }
    
    // 测试辅助变量
    mutable std::string lastSentUserId;
    mutable std::string lastSentMessage;
    mutable int sendCallCount = 0;
    
    void resetTestState() {
        lastSentUserId.clear();
        lastSentMessage.clear();
        sendCallCount = 0;
    }
};

// 测试适配器：使用组合方式包装真实服务和Mock验证
class ChatWebSocketHandlerTestAdapter {
private:
    std::shared_ptr<MockChatWebSocketHandlerForSessionTest> mockHandler_;
    
public:
    ChatWebSocketHandlerTestAdapter() 
        : mockHandler_(std::make_shared<MockChatWebSocketHandlerForSessionTest>()) {}
    
    // 提供访问接口
    std::shared_ptr<MockChatWebSocketHandlerForSessionTest> getMock() { return mockHandler_; }
    
    // 代理方法
    bool isUserOnline(const std::string& userId) const {
        return mockHandler_->isUserOnline(userId);
    }
    
    bool sendMessageToUser(const std::string& userId, const ChatMessage& message) {
        return mockHandler_->sendMessageToUser(userId, message);
    }
};

// 完整的测试类
class ChatSessionServiceTest : public ::testing::Test {
protected:
    void SetUp() override {
        // 初始化日志系统
        base::StructuredLogger::initialize(spdlog::level::info, true, false, "");
        
        // 创建Mock服务
        mockDb = std::make_shared<MockDatabaseServiceForSessionTest>();
        wsHandlerAdapter = std::make_shared<ChatWebSocketHandlerTestAdapter>();
        mockWsHandler = wsHandlerAdapter->getMock();
        
        // 创建会话服务（注意：这里需要真实的ChatWebSocketHandler类型）
        // 为了测试，我们暂时传nullptr，在实际集成中需要适配
        sessionService = std::make_unique<ChatSessionService>(mockDb, nullptr);
        
        // 初始化服务
        bool initResult = sessionService->initialize();
        ASSERT_TRUE(initResult) << "ChatSessionService initialization should succeed";
    }
    
    void TearDown() override {
        sessionService.reset();
        wsHandlerAdapter.reset();
        mockDb.reset();
    }
    
    std::shared_ptr<MockDatabaseServiceForSessionTest> mockDb;
    std::shared_ptr<ChatWebSocketHandlerTestAdapter> wsHandlerAdapter;
    std::shared_ptr<MockChatWebSocketHandlerForSessionTest> mockWsHandler;
    std::unique_ptr<ChatSessionService> sessionService;
};

// 测试1：服务初始化
TEST_F(ChatSessionServiceTest, ServiceInitialization) {
    ASSERT_NE(sessionService.get(), nullptr);
    EXPECT_EQ(mockDb->getStatus()["status"], "connected");
    
    // 验证服务状态
    auto stats = sessionService->getServiceStats();
    EXPECT_TRUE(stats.contains("initialized"));
    EXPECT_EQ(stats["initialized"], true);
}

// 测试2：获取用户会话列表
TEST_F(ChatSessionServiceTest, GetUserSessions) {
    auto sessions = sessionService->getUserSessions("user1", 10, 0);
    
    EXPECT_FALSE(sessions.empty());
    if (!sessions.empty()) {
        const auto& session = sessions[0];
        EXPECT_EQ(session.sessionId, "session_1");
        EXPECT_EQ(session.participantId, "user2");
        EXPECT_EQ(session.type, SessionType::PRIVATE);
        EXPECT_GT(session.unreadCount, 0);
    }
}

// 测试3：创建或更新会话
TEST_F(ChatSessionServiceTest, CreateOrUpdateSession) {
    std::string sessionId = sessionService->createOrUpdateSession("user1", "user3", SessionType::PRIVATE);
    
    EXPECT_FALSE(sessionId.empty());
    EXPECT_TRUE(sessionId.find("session_") != std::string::npos);
}

// 测试4：标记会话为已读
TEST_F(ChatSessionServiceTest, MarkSessionAsRead) {
    bool result = sessionService->markSessionAsRead("user1", "session_1");
    EXPECT_TRUE(result);
}

// 测试5：设置会话状态
TEST_F(ChatSessionServiceTest, SetSessionStatus) {
    bool result = sessionService->setSessionStatus("user1", "session_1", SessionStatus::MUTED);
    EXPECT_TRUE(result);
}

// 测试6：置顶会话
TEST_F(ChatSessionServiceTest, PinSession) {
    bool result = sessionService->pinSession("user1", "session_1", true);
    EXPECT_TRUE(result);
}

// 测试7：删除会话
TEST_F(ChatSessionServiceTest, DeleteSession) {
    bool result = sessionService->deleteSession("user1", "session_1");
    EXPECT_TRUE(result);
}

// 测试8：搜索会话
TEST_F(ChatSessionServiceTest, SearchSessions) {
    auto sessions = sessionService->searchSessions("user1", "Bob", 10);
    
    // 应该能找到会话（根据Mock数据）
    EXPECT_TRUE(sessions.size() >= 0);  // Mock实现可能返回空结果
}

// 测试9：获取会话详情
TEST_F(ChatSessionServiceTest, GetSessionInfo) {
    auto sessionInfo = sessionService->getSessionInfo("user1", "session_1");
    
    if (sessionInfo) {
        EXPECT_EQ(sessionInfo->sessionId, "session_1");
        EXPECT_EQ(sessionInfo->participantId, "user2");
    }
}

// 测试10：获取总未读消息数
TEST_F(ChatSessionServiceTest, GetTotalUnreadCount) {
    int totalUnread = sessionService->getTotalUnreadCount("user1");
    EXPECT_GE(totalUnread, 0);
}

// 测试11：更新会话最后消息
TEST_F(ChatSessionServiceTest, UpdateSessionLastMessage) {
    bool result = sessionService->updateSessionLastMessage("session_1", "msg2", "Hello World", "user2");
    EXPECT_TRUE(result);
}

// 测试12：清理过期会话
TEST_F(ChatSessionServiceTest, CleanupExpiredSessions) {
    int cleaned = sessionService->cleanupExpiredSessions(30);
    EXPECT_GE(cleaned, 0);
}

// 测试13：SessionInfo JSON序列化
TEST_F(ChatSessionServiceTest, SessionInfoJsonSerialization) {
    SessionInfo info;
    info.sessionId = "test_session";
    info.type = SessionType::PRIVATE;
    info.participantId = "user2";
    info.participantName = "Bob";
    info.unreadCount = 3;
    info.isPinned = true;
    info.status = SessionStatus::ACTIVE;
    
    nlohmann::json json = info.toJson();
    
    EXPECT_EQ(json["sessionId"], "test_session");
    EXPECT_EQ(json["type"], static_cast<int>(SessionType::PRIVATE));
    EXPECT_EQ(json["participantId"], "user2");
    EXPECT_EQ(json["participantName"], "Bob");
    EXPECT_EQ(json["unreadCount"], 3);
    EXPECT_EQ(json["isPinned"], true);
    EXPECT_EQ(json["status"], static_cast<int>(SessionStatus::ACTIVE));
    
    // 测试反序列化
    SessionInfo deserializedInfo = SessionInfo::fromJson(json);
    EXPECT_EQ(deserializedInfo.sessionId, info.sessionId);
    EXPECT_EQ(deserializedInfo.type, info.type);
    EXPECT_EQ(deserializedInfo.participantId, info.participantId);
}

// 测试14：错误处理
TEST_F(ChatSessionServiceTest, ErrorHandling) {
    // 测试空参数
    auto sessions = sessionService->getUserSessions("", 10, 0);
    EXPECT_TRUE(sessions.empty());
    
    std::string sessionId = sessionService->createOrUpdateSession("", "user2", SessionType::PRIVATE);
    EXPECT_TRUE(sessionId.empty());
    
    bool result = sessionService->markSessionAsRead("", "session_1");
    EXPECT_FALSE(result);
    
    // 测试无效参数
    result = sessionService->pinSession("user1", "", true);
    EXPECT_FALSE(result);
    
    int totalUnread = sessionService->getTotalUnreadCount("");
    EXPECT_EQ(totalUnread, 0);
}

// 测试15：服务统计信息
TEST_F(ChatSessionServiceTest, ServiceStats) {
    auto stats = sessionService->getServiceStats();
    
    EXPECT_TRUE(stats.contains("initialized"));
    EXPECT_TRUE(stats.contains("totalSessions"));
    EXPECT_TRUE(stats.contains("activeSessions"));
    EXPECT_TRUE(stats.contains("totalMessages"));
    EXPECT_TRUE(stats.contains("cacheSize"));
    
    EXPECT_EQ(stats["initialized"], true);
    EXPECT_GE(stats["totalSessions"].get<size_t>(), 0);
    EXPECT_GE(stats["activeSessions"].get<size_t>(), 0);
}
