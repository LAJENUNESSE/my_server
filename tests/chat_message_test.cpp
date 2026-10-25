#include <gtest/gtest.h>
#include "base/ChatMessageService.h"
#include "base/ChatWebSocketHandler.h"
#include "base/DatabaseService.h"
#include "base/StructuredLogger.h"
#include <memory>
#include <thread>
#include <chrono>

namespace chat {

class MockDatabaseService : public base::IDatabaseService {
public:
    MockDatabaseService() = default;
    ~MockDatabaseService() override = default;

    // 实现所有纯虚函数
    nlohmann::json executeQuery(const std::string& sql) override {
        if (sql.find("SELECT") != std::string::npos) {
            return nlohmann::json::array();
        }
        return nlohmann::json{};
    }

    int executeUpdate(const std::string& sql) override {
        return 1; // 模拟影响一行
    }

    bool executeTransaction(const std::vector<std::string>& operations) override {
        return true; // 模拟成功
    }

    nlohmann::json getStatus() override {
        return nlohmann::json{
            {"service", "MockDatabaseService"},
            {"status", "operational"},
            {"type", "mock"}
        };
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
};

class ChatMessageServiceTest : public ::testing::Test {
protected:
    void SetUp() override {
        // 初始化日志系统
        base::StructuredLogger::initialize();
        
        // 创建模拟数据库服务
        mockDbService_ = std::make_shared<MockDatabaseService>();
        
        // 创建WebSocket处理器
        wsHandler_ = std::make_shared<ChatWebSocketHandler>();
        // 注意：我们不调用 initialize() 因为没有真实的 WebSocketManager
        // wsHandler_->initialize();
        
        // 创建消息服务
        messageService_ = std::make_shared<ChatMessageService>(mockDbService_, wsHandler_);
        messageService_->initialize();
    }
    
    void TearDown() override {
        messageService_.reset();
        wsHandler_.reset();
        mockDbService_.reset();
    }

protected:
    std::shared_ptr<MockDatabaseService> mockDbService_;
    std::shared_ptr<ChatWebSocketHandler> wsHandler_;
    std::shared_ptr<ChatMessageService> messageService_;
};

TEST_F(ChatMessageServiceTest, ServiceInitialization) {
    EXPECT_TRUE(messageService_ != nullptr);
    
    // 测试服务统计信息
    auto stats = messageService_->getServiceStats();
    EXPECT_TRUE(stats.contains("totalMessagesSent"));
    EXPECT_TRUE(stats.contains("totalMessagesReceived"));
    EXPECT_TRUE(stats.contains("webSocketStats"));
    
    std::cout << "Service Stats: " << stats.dump(2) << std::endl;
}

TEST_F(ChatMessageServiceTest, MessageValidation) {
    // 测试有效消息
    ChatMessage validMsg;
    validMsg.messageId = "test_msg_001";
    validMsg.senderId = "user123";
    validMsg.receiverId = "user456";
    validMsg.conversationId = "conv_123_456";
    validMsg.type = ChatMessageType::TEXT;
    validMsg.content = "Hello, this is a test message!";
    validMsg.timestamp = "2025-08-04T12:00:00Z";
    
    // 测试消息发送（由于使用模拟数据库，会返回数据库错误，但验证了消息格式）
    auto result = messageService_->sendMessage(validMsg);
    EXPECT_NE(result, MessageSendResult::INVALID_MESSAGE);
    
    std::cout << "Send result: " << messageResultToString(result) << std::endl;
}

TEST_F(ChatMessageServiceTest, ChatMessageJsonSerialization) {
    ChatMessage msg;
    msg.messageId = "test_001";
    msg.senderId = "alice";
    msg.receiverId = "bob";
    msg.conversationId = "alice_bob";
    msg.type = ChatMessageType::TEXT;
    msg.content = "Hello Bob!";
    msg.timestamp = "2025-08-04T12:00:00Z";
    msg.metadata = nlohmann::json{{"priority", "high"}};
    
    // 测试序列化
    auto json = msg.toJson();
    EXPECT_EQ(json["messageId"], "test_001");
    EXPECT_EQ(json["senderId"], "alice");
    EXPECT_EQ(json["receiverId"], "bob");
    EXPECT_EQ(json["content"], "Hello Bob!");
    
    std::cout << "Message JSON: " << json.dump(2) << std::endl;
    
    // 测试反序列化
    auto deserializedMsg = ChatMessage::fromJson(json);
    EXPECT_EQ(deserializedMsg.messageId, msg.messageId);
    EXPECT_EQ(deserializedMsg.senderId, msg.senderId);
    EXPECT_EQ(deserializedMsg.receiverId, msg.receiverId);
    EXPECT_EQ(deserializedMsg.content, msg.content);
    EXPECT_EQ(deserializedMsg.metadata["priority"], "high");
}

TEST_F(ChatMessageServiceTest, WebSocketConnectionManagement) {
    // 测试在线用户管理
    auto onlineUsers = wsHandler_->getOnlineUsers();
    EXPECT_TRUE(onlineUsers.empty());
    
    // 测试用户在线状态检查
    bool isOnline = wsHandler_->isUserOnline("testuser");
    EXPECT_FALSE(isOnline);
    
    // 测试连接统计
    auto connStats = wsHandler_->getConnectionStats();
    EXPECT_EQ(connStats["totalConnections"], 0);
    EXPECT_EQ(connStats["onlineUsers"], 0);
    
    std::cout << "Connection Stats: " << connStats.dump(2) << std::endl;
}

TEST_F(ChatMessageServiceTest, MessageTypeHandling) {
    // 测试不同类型的消息
    std::vector<ChatMessageType> messageTypes = {
        ChatMessageType::TEXT,
        ChatMessageType::IMAGE,
        ChatMessageType::FILE,
        ChatMessageType::VOICE,
        ChatMessageType::SYSTEM,
        ChatMessageType::HEARTBEAT
    };
    
    for (auto msgType : messageTypes) {
        ChatMessage msg;
        msg.messageId = "test_" + std::to_string(static_cast<int>(msgType));
        msg.senderId = "sender123";
        msg.receiverId = "receiver456";
        msg.type = msgType;
        msg.content = "Test content for type " + std::to_string(static_cast<int>(msgType));
        
        auto json = msg.toJson();
        auto deserializedMsg = ChatMessage::fromJson(json);
        
        EXPECT_EQ(deserializedMsg.type, msgType);
        EXPECT_EQ(deserializedMsg.content, msg.content);
    }
}

TEST_F(ChatMessageServiceTest, UnreadMessageCount) {
    // 测试未读消息计数（使用模拟数据库）
    int unreadCount = messageService_->getUnreadMessageCount("testuser");
    EXPECT_GE(unreadCount, 0);  // 模拟数据库返回0
    
    std::cout << "Unread message count: " << unreadCount << std::endl;
}

TEST_F(ChatMessageServiceTest, UserConversations) {
    // 测试获取用户会话列表
    auto conversations = messageService_->getUserConversations("testuser");
    EXPECT_TRUE(conversations.empty());  // 模拟数据库返回空列表
    
    std::cout << "User conversations count: " << conversations.size() << std::endl;
}

TEST_F(ChatMessageServiceTest, MessageSearch) {
    // 测试消息搜索功能
    auto searchResults = messageService_->searchMessages("testuser", "hello", "", 10);
    EXPECT_TRUE(searchResults.empty());  // 模拟数据库返回空结果
    
    std::cout << "Search results count: " << searchResults.size() << std::endl;
}

TEST_F(ChatMessageServiceTest, LongMessageHandling) {
    ChatMessage longMsg;
    longMsg.messageId = "long_msg_001";
    longMsg.senderId = "user123";
    longMsg.receiverId = "user456";
    longMsg.type = ChatMessageType::TEXT;
    
    // 创建一个很长的消息（超过10KB限制）
    longMsg.content = std::string(15000, 'A');  // 15KB的消息
    
    auto result = messageService_->sendMessage(longMsg);
    EXPECT_EQ(result, MessageSendResult::INVALID_MESSAGE);
    
    std::cout << "Long message test result: " << messageResultToString(result) << std::endl;
}

TEST_F(ChatMessageServiceTest, SelfMessageHandling) {
    ChatMessage selfMsg;
    selfMsg.messageId = "self_msg_001";
    selfMsg.senderId = "user123";
    selfMsg.receiverId = "user123";  // 相同的发送者和接收者
    selfMsg.type = ChatMessageType::TEXT;
    selfMsg.content = "Self message test";
    
    auto result = messageService_->sendMessage(selfMsg);
    EXPECT_EQ(result, MessageSendResult::INVALID_MESSAGE); // 修正：应该是INVALID_MESSAGE而不是PERMISSION_DENIED
    
    std::cout << "Self message test result: " << messageResultToString(result) << std::endl;
}

TEST_F(ChatMessageServiceTest, MessageHistoryRetrieval) {
    // 测试消息历史获取
    auto history = messageService_->getMessageHistory("user123", "conv_123_456", "", 50);
    EXPECT_TRUE(history.empty());  // 模拟数据库返回空结果
    
    std::cout << "Message history count: " << history.size() << std::endl;
}

// 性能测试
TEST_F(ChatMessageServiceTest, MessageCreationPerformance) {
    const int messageCount = 1000;
    auto startTime = std::chrono::high_resolution_clock::now();
    
    for (int i = 0; i < messageCount; ++i) {
        ChatMessage msg;
        msg.messageId = "perf_test_" + std::to_string(i);
        msg.senderId = "sender" + std::to_string(i % 100);
        msg.receiverId = "receiver" + std::to_string((i + 1) % 100);
        msg.type = ChatMessageType::TEXT;
        msg.content = "Performance test message " + std::to_string(i);
        
        auto json = msg.toJson();
        auto deserializedMsg = ChatMessage::fromJson(json);
        
        EXPECT_EQ(deserializedMsg.messageId, msg.messageId);
    }
    
    auto endTime = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(endTime - startTime);
    
    std::cout << "Performance test: " << messageCount << " messages processed in " 
              << duration.count() << " microseconds" << std::endl;
    std::cout << "Average per message: " << (duration.count() / messageCount) << " microseconds" << std::endl;
    
    // 确保性能在合理范围内（每条消息处理时间小于100微秒）
    EXPECT_LT(duration.count() / messageCount, 100);
}

} // namespace chat
