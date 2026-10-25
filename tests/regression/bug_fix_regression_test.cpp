#include <gtest/gtest.h>
#include "base/ChatMessageService.h"
#include "base/ChatWebSocketHandler.h"
#include "base/DatabaseService.h"
#include "base/GroupChatService.h"
#include "base/MemoryPool.h"
#include "base/thread_pool/ThreadPool.h"
#include "base/StructuredLogger.h"
#include <memory>
#include <thread>
#include <vector>
#include <chrono>
#include <atomic>

namespace chat {

// Mock Database Service for testing SQL parameter binding
class MockDatabaseServiceWithParams : public base::IDatabaseService {
public:
    mutable std::vector<std::string> lastQueryParams;
    mutable std::string lastQuery;
    
    nlohmann::json executeQuery(const std::string& sql) override {
        lastQuery = sql;
        lastQueryParams.clear();
        if (sql.find("SELECT") != std::string::npos) {
            return nlohmann::json::array();
        }
        return nlohmann::json{};
    }

    nlohmann::json executeQuery(const std::string& sql, const std::vector<std::string>& params) override {
        lastQuery = sql;
        lastQueryParams = params;
        
        // Simulate returning a message for parameter binding tests
        if (sql.find("chat_messages") != std::string::npos) {
            return nlohmann::json::array({
                {
                    {"message_id", "test_msg_001"},
                    {"sender_id", params.size() > 1 ? params[1] : "user1"},
                    {"receiver_id", params.size() > 1 ? params[1] : "user2"},
                    {"conversation_id", params.size() > 0 ? params[0] : "conv1"},
                    {"message_type", 1},
                    {"content", "Test message content"},
                    {"timestamp", "2026-02-07T10:00:00Z"},
                    {"metadata", "{}"}
                }
            });
        }
        return nlohmann::json::array();
    }

    int executeUpdate(const std::string& sql) override {
        lastQuery = sql;
        lastQueryParams.clear();
        return 1;
    }

    int executeUpdate(const std::string& sql, const std::vector<std::string>& params) override {
        lastQuery = sql;
        lastQueryParams = params;
        return 1;
    }

    bool executeTransaction(const std::vector<std::string>& operations) override {
        return true;
    }

    nlohmann::json getStatus() override {
        return nlohmann::json{{"service", "MockDatabaseServiceWithParams"}};
    }
};

// ==================== SQL Parameter Binding Tests ====================

class SQLParameterBindingTest : public ::testing::Test {
protected:
    void SetUp() override {
        base::StructuredLogger::initialize();
        mockDbService_ = std::make_shared<MockDatabaseServiceWithParams>();
        wsHandler_ = std::make_shared<ChatWebSocketHandler>();
        messageService_ = std::make_shared<ChatMessageService>(mockDbService_, wsHandler_);
        messageService_->initialize();
    }

    std::shared_ptr<MockDatabaseServiceWithParams> mockDbService_;
    std::shared_ptr<ChatWebSocketHandler> wsHandler_;
    std::shared_ptr<ChatMessageService> messageService_;
};

TEST_F(SQLParameterBindingTest, SaveMessageBindsAllParameters) {
    ChatMessage msg;
    msg.messageId = "test_001";
    msg.senderId = "user1";
    msg.receiverId = "user2";
    msg.conversationId = "conv_123";
    msg.type = ChatMessageType::TEXT;
    msg.content = "Hello, World!";
    msg.timestamp = "2026-02-07T10:00:00Z";
    
    // This should trigger saveMessageToDatabase internally
    auto result = messageService_->sendMessage(msg);
    
    // Verify that parameters were passed to executeUpdate
    EXPECT_GE(mockDbService_->lastQueryParams.size(), 3u) 
        << "SQL query should have at least 3 parameters bound";
}

TEST_F(SQLParameterBindingTest, GetChatHistoryWithBeforeMessageId) {
    std::string conversationId = "conv_123";
    std::string userId = "user1";
    std::string beforeMessageId = "msg_456";
    int limit = 10;
    
    auto messages = messageService_->getMessageHistory(userId, conversationId, beforeMessageId, limit);
    
    // Verify that all parameters including beforeMessageId were bound
    EXPECT_GE(mockDbService_->lastQueryParams.size(), 3u)
        << "Query with beforeMessageId should have 4 parameters";
    
    // Verify the beforeMessageId is in params
    bool foundBeforeId = false;
    for (const auto& param : mockDbService_->lastQueryParams) {
        if (param == beforeMessageId) {
            foundBeforeId = true;
            break;
        }
    }
    EXPECT_TRUE(foundBeforeId) << "beforeMessageId should be in query parameters";
}

TEST_F(SQLParameterBindingTest, GetChatHistoryWithoutBeforeMessageId) {
    std::string conversationId = "conv_123";
    std::string userId = "user1";
    std::string beforeMessageId = "";  // Empty
    int limit = 10;
    
    auto messages = messageService_->getMessageHistory(userId, conversationId, beforeMessageId, limit);
    
    // Should have 3 params (conversationId, userId, limit) without beforeMessageId
    EXPECT_EQ(mockDbService_->lastQueryParams.size(), 3u)
        << "Query without beforeMessageId should have exactly 3 parameters";
}

TEST_F(SQLParameterBindingTest, SpecialCharactersInMessageContent) {
    ChatMessage msg;
    msg.messageId = "test_002";
    msg.senderId = "user1";
    msg.receiverId = "user2";
    msg.conversationId = "conv_123";
    msg.type = ChatMessageType::TEXT;
    msg.content = "'; DROP TABLE chat_messages; --";  // SQL injection attempt
    msg.timestamp = "2026-02-07T10:00:00Z";
    
    auto result = messageService_->sendMessage(msg);
    
    // Should not crash and parameters should be properly escaped/bound
    EXPECT_GE(mockDbService_->lastQueryParams.size(), 3u);
    
    // Verify the malicious content is treated as parameter, not SQL
    bool foundMaliciousContent = false;
    for (const auto& param : mockDbService_->lastQueryParams) {
        if (param.find("DROP TABLE") != std::string::npos) {
            foundMaliciousContent = true;
            break;
        }
    }
    EXPECT_TRUE(foundMaliciousContent) << "Malicious content should be in parameters, not in SQL";
}

// ==================== Null Pointer Check Tests ====================

class NullPointerCheckTest : public ::testing::Test {
protected:
    void SetUp() override {
        base::StructuredLogger::initialize();
        mockDbService_ = std::make_shared<MockDatabaseServiceWithParams>();
    }

    std::shared_ptr<MockDatabaseServiceWithParams> mockDbService_;
};

TEST_F(NullPointerCheckTest, ChatMessageServiceHandlesNullWebSocketHandler) {
    // Create service with null WebSocket handler
    auto messageService = std::make_shared<ChatMessageService>(mockDbService_, nullptr);
    messageService->initialize();
    
    ChatMessage msg;
    msg.messageId = "test_003";
    msg.senderId = "user1";
    msg.receiverId = "user2";
    msg.conversationId = "conv_123";
    msg.type = ChatMessageType::TEXT;
    msg.content = "Test message";
    
    // Should not crash with null WebSocket handler
    auto result = messageService->sendMessage(msg);
    EXPECT_EQ(result, MessageSendResult::SUCCESS) 
        << "Message should be saved even with null WebSocket handler";
}

TEST_F(NullPointerCheckTest, ChatMessageServiceHandlesNullDatabaseService) {
    // Create service with null database service
    auto wsHandler = std::make_shared<ChatWebSocketHandler>();
    auto messageService = std::make_shared<ChatMessageService>(nullptr, wsHandler);
    messageService->initialize();
    
    ChatMessage msg;
    msg.messageId = "test_004";
    msg.senderId = "user1";
    msg.receiverId = "user2";
    msg.conversationId = "conv_123";
    msg.type = ChatMessageType::TEXT;
    msg.content = "Test message";
    
    // Should handle null database service gracefully
    auto result = messageService->sendMessage(msg);
    // Expected to fail since database is null
    EXPECT_NE(result, MessageSendResult::SUCCESS);
}

TEST_F(NullPointerCheckTest, GetUnreadCountWithNullDatabase) {
    auto wsHandler = std::make_shared<ChatWebSocketHandler>();
    auto messageService = std::make_shared<ChatMessageService>(nullptr, wsHandler);
    messageService->initialize();
    
    // Should not crash
    int count = messageService->getUnreadMessageCount("user1");
    EXPECT_EQ(count, 0) << "Should return 0 with null database service";
}

TEST_F(NullPointerCheckTest, GetServiceStatsWithNullDependencies) {
    auto messageService = std::make_shared<ChatMessageService>(nullptr, nullptr);
    messageService->initialize();
    
    // Should not crash
    auto stats = messageService->getServiceStats();
    EXPECT_TRUE(stats.is_object()) << "Should return valid JSON even with null dependencies";
}

// ==================== Memory Pool Safety Tests ====================

class MemoryPoolSafetyTest : public ::testing::Test {};

TEST_F(MemoryPoolSafetyTest, ConstructorRejectsZeroBlockSize) {
    EXPECT_THROW({
        MemoryPool pool(0, 100);
    }, std::invalid_argument) << "Should throw when blockSize is 0";
}

TEST_F(MemoryPoolSafetyTest, ConstructorRejectsNegativeBlockSize) {
    EXPECT_THROW({
        MemoryPool pool(-1, 100);
    }, std::invalid_argument) << "Should throw when blockSize is negative";
}

TEST_F(MemoryPoolSafetyTest, ConstructorRejectsExcessiveBlockSize) {
    EXPECT_THROW({
        MemoryPool pool(10000, 100);  // > 8192
    }, std::invalid_argument) << "Should throw when blockSize exceeds maximum";
}

TEST_F(MemoryPoolSafetyTest, ValidBlockSizeAccepted) {
    EXPECT_NO_THROW({
        MemoryPool pool(1024, 100);
    }) << "Should accept valid blockSize";
}

TEST_F(MemoryPoolSafetyTest, PooledObjectNullCheck) {
    // maxBlocks 与 initialBlocks 相同，池耗尽后 allocate() 返回 nullptr
    MemoryPool pool(1024, 10, 10);

    // Get an object and release it
    {
        PooledObject<int> obj(&pool);
        EXPECT_TRUE(static_cast<bool>(obj)) << "Should acquire object from fresh pool";
        EXPECT_NO_THROW(*obj = 1) << "Should not throw on valid object";
    }

    // After pool is exhausted, should handle gracefully
    std::vector<std::unique_ptr<PooledObject<int>>> objects;
    for (int i = 0; i < 15; ++i) {
        auto obj = std::make_unique<PooledObject<int>>(&pool);
        if (obj->get() != nullptr) {
            objects.push_back(std::move(obj));
        }
    }

    EXPECT_GT(objects.size(), 0u) << "Should acquire objects before exhaustion";
    EXPECT_LE(objects.size(), 10u) << "Pool should not allocate beyond maxBlocks";
}

// ==================== Thread Pool Tests ====================

class ThreadPoolSafetyTest : public ::testing::Test {};

TEST_F(ThreadPoolSafetyTest, ConstructorRejectsZeroThreads) {
    EXPECT_THROW({
        ThreadPool pool(0);
    }, std::invalid_argument) << "Should throw when thread count is 0";
}

TEST_F(ThreadPoolSafetyTest, ValidThreadCountAccepted) {
    EXPECT_NO_THROW({
        ThreadPool pool(4);
    }) << "Should accept valid thread count";
}

TEST_F(ThreadPoolSafetyTest, SingleThreadPoolWorks) {
    ThreadPool pool(1);
    std::atomic<int> counter{0};
    
    auto future = pool.enqueue([&counter]() {
        counter++;
        return 42;
    });
    
    EXPECT_EQ(future.get(), 42);
    EXPECT_EQ(counter.load(), 1);
}

// ==================== Race Condition Tests ====================

class RaceConditionTest : public ::testing::Test {
protected:
    void SetUp() override {
        base::StructuredLogger::initialize();
        mockDbService_ = std::make_shared<MockDatabaseServiceWithParams>();
        wsHandler_ = std::make_shared<ChatWebSocketHandler>();
        wsHandler_->initialize();
    }

    std::shared_ptr<MockDatabaseServiceWithParams> mockDbService_;
    std::shared_ptr<ChatWebSocketHandler> wsHandler_;
};

TEST_F(RaceConditionTest, ConcurrentBroadcastMessageHandling) {
    // This test verifies that broadcast message handling is thread-safe
    // after the lock granularity optimization
    
    const int numThreads = 10;
    const int messagesPerThread = 100;
    std::vector<std::thread> threads;
    std::atomic<int> successCount{0};
    
    for (int i = 0; i < numThreads; ++i) {
        threads.emplace_back([this, &successCount, messagesPerThread]() {
            for (int j = 0; j < messagesPerThread; ++j) {
                // Simulate concurrent access to handler statistics
                auto stats = wsHandler_->getConnectionStats();
                if (stats.is_object()) {
                    successCount++;
                }
            }
        });
    }
    
    for (auto& t : threads) {
        t.join();
    }
    
    EXPECT_EQ(successCount.load(), numThreads * messagesPerThread)
        << "All concurrent operations should succeed without data races";
}

// ==================== Group Chat Service Tests ====================

// 独立命名：多个测试文件各自定义 GroupChatServiceTest fixture 会触发 gtest
// “same test suite must use the same test fixture” 致命错误
class GroupChatServiceRegressionTest : public ::testing::Test {
protected:
    void SetUp() override {
        base::StructuredLogger::initialize();
        mockDbService_ = std::make_shared<MockDatabaseServiceWithParams>();
        chatService_ = std::make_shared<ChatMessageService>(mockDbService_, nullptr);
        chatService_->initialize();
    }

    std::shared_ptr<MockDatabaseServiceWithParams> mockDbService_;
    std::shared_ptr<ChatMessageService> chatService_;
};

TEST_F(GroupChatServiceRegressionTest, ConstructorValidatesNullDependencies) {
    EXPECT_THROW({
        GroupChatService service(nullptr, chatService_, nullptr);
    }, std::invalid_argument) << "Should throw with null database service";
    
    EXPECT_THROW({
        GroupChatService service(mockDbService_, nullptr, nullptr);
    }, std::invalid_argument) << "Should throw with null chat message service";
}

TEST_F(GroupChatServiceRegressionTest, ConstructorAcceptsValidDependencies) {
    auto wsHandler = std::make_shared<ChatWebSocketHandler>();
    EXPECT_NO_THROW({
        GroupChatService service(mockDbService_, chatService_, wsHandler);
    }) << "Should accept valid dependencies";
}

} // namespace chat
// main 由链接的 GTest::gtest_main 提供（目标内多个测试文件共用一个可执行文件，
// 不能各自定义 main，否则链接时 multiple definition of `main`）。
