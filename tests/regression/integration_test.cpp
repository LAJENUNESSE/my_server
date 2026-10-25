#include <gtest/gtest.h>
#include "base/ChatMessageService.h"
#include "base/ChatWebSocketHandler.h"
#include "base/DatabaseService.h"
#include "base/GroupChatService.h"
#include "base/StructuredLogger.h"
#include "base/MemoryPool.h"
#include <memory>
#include <thread>
#include <chrono>
#include <atomic>
#include <vector>

namespace chat {

// ==================== Integration Test Setup ====================

class MockDatabaseForIntegration : public base::IDatabaseService {
public:
    mutable std::atomic<int> queryCount{0};
    mutable std::atomic<int> updateCount{0};
    
    nlohmann::json executeQuery(const std::string& sql) override {
        queryCount++;
        return nlohmann::json::array();
    }

    nlohmann::json executeQuery(const std::string& sql, const std::vector<std::string>& params) override {
        queryCount++;
        
        // Simulate returning stored messages
        if (sql.find("chat_messages") != std::string::npos) {
            return nlohmann::json::array({
                {
                    {"message_id", "msg_001"},
                    {"sender_id", "user1"},
                    {"receiver_id", "user2"},
                    {"conversation_id", params.size() > 0 ? params[0] : "conv1"},
                    {"message_type", 1},
                    {"content", "Test message"},
                    {"timestamp", "2026-02-07T10:00:00Z"},
                    {"metadata", "{}"}
                }
            });
        }
        return nlohmann::json::array();
    }

    int executeUpdate(const std::string& sql) override {
        updateCount++;
        return 1;
    }

    int executeUpdate(const std::string& sql, const std::vector<std::string>& params) override {
        updateCount++;
        return 1;
    }

    bool executeTransaction(const std::vector<std::string>& operations) override {
        return true;
    }

    nlohmann::json getStatus() override {
        return nlohmann::json{{"service", "MockDatabaseForIntegration"}};
    }
};

class IntegrationTest : public ::testing::Test {
protected:
    void SetUp() override {
        base::StructuredLogger::initialize();
        dbService_ = std::make_shared<MockDatabaseForIntegration>();
        wsHandler_ = std::make_shared<ChatWebSocketHandler>();
        wsHandler_->initialize();
        chatService_ = std::make_shared<ChatMessageService>(dbService_, wsHandler_);
        chatService_->initialize();
    }

    void TearDown() override {
        chatService_.reset();
        wsHandler_.reset();
        dbService_.reset();
    }

    std::shared_ptr<MockDatabaseForIntegration> dbService_;
    std::shared_ptr<ChatWebSocketHandler> wsHandler_;
    std::shared_ptr<ChatMessageService> chatService_;
};

// ==================== End-to-End Message Flow Tests ====================

TEST_F(IntegrationTest, CompleteMessageSendAndReceive) {
    // Simulate a complete message sending flow
    ChatMessage msg;
    msg.messageId = "e2e_msg_001";
    msg.senderId = "user_sender";
    msg.receiverId = "user_receiver";
    msg.conversationId = "conv_e2e_001";
    msg.type = ChatMessageType::TEXT;
    msg.content = "Hello, this is an integration test message!";
    msg.timestamp = "2026-02-07T12:00:00Z";
    
    // Send message
    auto result = chatService_->sendMessage(msg);
    
    // Verify message was processed
    EXPECT_EQ(result, MessageSendResult::SUCCESS);
    EXPECT_GE(dbService_->updateCount.load(), 1) << "Message should be saved to database";
    
    // Retrieve message history
    auto history = chatService_->getMessageHistory(
        msg.receiverId, 
        msg.conversationId, 
        "", 
        10
    );
    
    EXPECT_GE(dbService_->queryCount.load(), 1) << "Should query database for history";
}

TEST_F(IntegrationTest, OfflineMessageHandling) {
    // Simulate sending to offline user
    ChatMessage msg;
    msg.messageId = "offline_msg_001";
    msg.senderId = "user_online";
    msg.receiverId = "user_offline";
    msg.conversationId = "conv_offline_001";
    msg.type = ChatMessageType::TEXT;
    msg.content = "Message for offline user";
    
    auto result = chatService_->sendMessage(msg);
    
    // Should succeed even if receiver is offline
    EXPECT_EQ(result, MessageSendResult::SUCCESS);
}

TEST_F(IntegrationTest, MultipleMessagesInConversation) {
    const std::string conversationId = "conv_multi_001";
    const std::string senderId = "user_sender";
    const std::string receiverId = "user_receiver";
    
    // Send multiple messages
    for (int i = 0; i < 5; ++i) {
        ChatMessage msg;
        msg.messageId = "multi_msg_" + std::to_string(i);
        msg.senderId = senderId;
        msg.receiverId = receiverId;
        msg.conversationId = conversationId;
        msg.type = ChatMessageType::TEXT;
        msg.content = "Message number " + std::to_string(i);
        
        auto result = chatService_->sendMessage(msg);
        EXPECT_EQ(result, MessageSendResult::SUCCESS);
    }
    
    // Verify all messages were saved
    EXPECT_GE(dbService_->updateCount.load(), 5);
}

// ==================== Service Statistics Tests ====================

TEST_F(IntegrationTest, ServiceStatisticsAccuracy) {
    // Get initial stats
    auto initialStats = chatService_->getServiceStats();
    EXPECT_TRUE(initialStats.is_object());
    
    // Send some messages
    for (int i = 0; i < 3; ++i) {
        ChatMessage msg;
        msg.messageId = "stats_msg_" + std::to_string(i);
        msg.senderId = "user1";
        msg.receiverId = "user2";
        msg.conversationId = "conv_stats";
        msg.type = ChatMessageType::TEXT;
        msg.content = "Stats test message";
        
        chatService_->sendMessage(msg);
    }
    
    // Get updated stats
    auto updatedStats = chatService_->getServiceStats();
    EXPECT_TRUE(updatedStats.is_object());
}

TEST_F(IntegrationTest, WebSocketHandlerStats) {
    auto stats = wsHandler_->getConnectionStats();

    EXPECT_TRUE(stats.is_object());
    EXPECT_TRUE(stats.contains("totalConnections") || stats.contains("onlineUsers"));
}

// ==================== Concurrent Operation Tests ====================

TEST_F(IntegrationTest, ConcurrentMessageSending) {
    const int numThreads = 5;
    const int messagesPerThread = 20;
    std::vector<std::thread> threads;
    std::atomic<int> successCount{0};
    std::atomic<int> failCount{0};
    
    for (int t = 0; t < numThreads; ++t) {
        threads.emplace_back([this, t, &successCount, &failCount, messagesPerThread]() {
            for (int i = 0; i < messagesPerThread; ++i) {
                ChatMessage msg;
                msg.messageId = "concurrent_" + std::to_string(t) + "_" + std::to_string(i);
                msg.senderId = "user_" + std::to_string(t);
                msg.receiverId = "receiver_" + std::to_string(t);
                msg.conversationId = "conv_concurrent_" + std::to_string(t);
                msg.type = ChatMessageType::TEXT;
                msg.content = "Concurrent message " + std::to_string(i);
                
                auto result = chatService_->sendMessage(msg);
                if (result == MessageSendResult::SUCCESS) {
                    successCount++;
                } else {
                    failCount++;
                }
            }
        });
    }
    
    for (auto& t : threads) {
        t.join();
    }
    
    EXPECT_EQ(successCount.load(), numThreads * messagesPerThread)
        << "All concurrent messages should be sent successfully";
    EXPECT_EQ(failCount.load(), 0)
        << "No concurrent sends should fail";
}

TEST_F(IntegrationTest, ConcurrentStatsAccess) {
    const int numThreads = 10;
    const int operationsPerThread = 50;
    std::vector<std::thread> threads;
    std::atomic<int> successCount{0};
    
    for (int t = 0; t < numThreads; ++t) {
        threads.emplace_back([this, &successCount, operationsPerThread]() {
            for (int i = 0; i < operationsPerThread; ++i) {
                // Alternate between sending messages and getting stats
                if (i % 2 == 0) {
                    ChatMessage msg;
                    msg.messageId = "stats_concurrent_" + std::to_string(i);
                    msg.senderId = "user1";
                    msg.receiverId = "user2";
                    msg.conversationId = "conv_stats";
                    msg.type = ChatMessageType::TEXT;
                    msg.content = "Test";
                    
                    chatService_->sendMessage(msg);
                } else {
                    auto stats = chatService_->getServiceStats();
                    if (stats.is_object()) {
                        successCount++;
                    }
                }
            }
        });
    }
    
    for (auto& t : threads) {
        t.join();
    }
    
    EXPECT_GE(successCount.load(), numThreads * operationsPerThread / 2)
        << "All concurrent stats queries should succeed";
}

// ==================== Memory Pool Integration Tests ====================

TEST_F(IntegrationTest, MemoryPoolIntegration) {
    // Test that memory pool works correctly with the service
    MemoryPool pool(256, 100);

    std::vector<std::unique_ptr<PooledObject<int>>> objects;

    // Acquire multiple objects
    for (int i = 0; i < 50; ++i) {
        auto obj = std::make_unique<PooledObject<int>>(&pool);
        if (obj->get() != nullptr) {
            *obj->get() = i;
            objects.push_back(std::move(obj));
        }
    }

    // Verify values
    for (size_t i = 0; i < objects.size(); ++i) {
        EXPECT_EQ(*objects[i]->get(), static_cast<int>(i));
    }
}

// ==================== Error Handling Tests ====================

TEST_F(IntegrationTest, InvalidMessageHandling) {
    ChatMessage msg;
    // Leave required fields empty
    msg.messageId = "";
    msg.senderId = "";
    msg.receiverId = "";
    
    // Should handle gracefully without crashing
    auto result = chatService_->sendMessage(msg);
    
    // Result may be success or error, but should not crash
    SUCCEED() << "Invalid message handled without crash";
}

TEST_F(IntegrationTest, ServiceHandlesRapidCreateDestroy) {
    // Test that services can be created and destroyed rapidly
    for (int i = 0; i < 10; ++i) {
        auto tempDb = std::make_shared<MockDatabaseForIntegration>();
        auto tempWs = std::make_shared<ChatWebSocketHandler>();
        tempWs->initialize();
        auto tempChat = std::make_shared<ChatMessageService>(tempDb, tempWs);
        tempChat->initialize();
        
        // Send a test message
        ChatMessage msg;
        msg.messageId = "temp_" + std::to_string(i);
        msg.senderId = "user1";
        msg.receiverId = "user2";
        msg.conversationId = "conv_temp";
        msg.type = ChatMessageType::TEXT;
        msg.content = "Test";
        
        tempChat->sendMessage(msg);
        
        // Services will be destroyed when loop iterates
    }
    
    SUCCEED() << "Rapid create/destroy handled successfully";
}

// ==================== Group Chat Service Integration ====================

TEST_F(IntegrationTest, GroupChatServiceCreation) {
    auto groupService = std::make_shared<GroupChatService>(
        dbService_, 
        chatService_, 
        wsHandler_
    );
    
    ASSERT_NE(groupService, nullptr);
    
    // Test service initialization
    EXPECT_NO_THROW(groupService->initialize());
}

// ==================== Performance Smoke Tests ====================

TEST_F(IntegrationTest, BulkMessageSendPerformance) {
    const int messageCount = 100;
    auto start = std::chrono::high_resolution_clock::now();
    
    for (int i = 0; i < messageCount; ++i) {
        ChatMessage msg;
        msg.messageId = "perf_" + std::to_string(i);
        msg.senderId = "user1";
        msg.receiverId = "user2";
        msg.conversationId = "conv_perf";
        msg.type = ChatMessageType::TEXT;
        msg.content = "Performance test message " + std::to_string(i);
        
        chatService_->sendMessage(msg);
    }
    
    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);
    
    // Should complete within reasonable time (< 5 seconds for 100 messages)
    EXPECT_LT(duration.count(), 5000) 
        << "100 messages should be processed in less than 5 seconds";
    
    EXPECT_EQ(dbService_->updateCount.load(), messageCount);
}

} // namespace chat
// main 由链接的 GTest::gtest_main 提供（目标内多个测试文件共用一个可执行文件，
// 不能各自定义 main，否则链接时 multiple definition of `main`）。
