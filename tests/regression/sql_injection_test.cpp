#include <gtest/gtest.h>
#include "base/ChatMessageService.h"
#include "base/GroupChatService.h"
#include "base/DatabaseService.h"
#include "base/StructuredLogger.h"
#include <memory>
#include <vector>
#include <string>

namespace chat {

// Mock Database Service that tracks SQL queries for injection detection
class SQLInjectionTrackingService : public base::IDatabaseService {
public:
    mutable std::vector<std::string> executedQueries;
    mutable std::vector<std::vector<std::string>> queryParams;
    
    nlohmann::json executeQuery(const std::string& sql) override {
        executedQueries.push_back(sql);
        queryParams.push_back({});
        return nlohmann::json::array();
    }

    nlohmann::json executeQuery(const std::string& sql, const std::vector<std::string>& params) override {
        executedQueries.push_back(sql);
        queryParams.push_back(params);
        return nlohmann::json::array();
    }

    int executeUpdate(const std::string& sql) override {
        executedQueries.push_back(sql);
        queryParams.push_back({});
        return 1;
    }

    int executeUpdate(const std::string& sql, const std::vector<std::string>& params) override {
        executedQueries.push_back(sql);
        queryParams.push_back(params);
        return 1;
    }

    bool executeTransaction(const std::vector<std::string>& operations) override {
        return true;
    }

    nlohmann::json getStatus() override {
        return nlohmann::json{{"service", "SQLInjectionTrackingService"}};
    }
    
    // Helper to check if any query contains unparameterized user input
    bool hasSQLInjectionRisk() const {
        for (size_t i = 0; i < executedQueries.size(); ++i) {
            const auto& sql = executedQueries[i];
            const auto& params = queryParams[i];
            
            // Check for common SQL injection patterns in the SQL string itself
            // (they should be in parameters instead)
            if (sql.find("';") != std::string::npos ||
                sql.find("--") != std::string::npos ||
                sql.find("/*") != std::string::npos ||
                sql.find("DROP") != std::string::npos ||
                sql.find("DELETE") != std::string::npos ||
                sql.find("INSERT") != std::string::npos && sql.find("$") == std::string::npos) {
                return true;
            }
        }
        return false;
    }
    
    void clear() {
        executedQueries.clear();
        queryParams.clear();
    }
};

class SQLInjectionPreventionTest : public ::testing::Test {
protected:
    void SetUp() override {
        base::StructuredLogger::initialize();
        dbService_ = std::make_shared<SQLInjectionTrackingService>();
        chatService_ = std::make_shared<ChatMessageService>(dbService_, nullptr);
        chatService_->initialize();
    }

    std::shared_ptr<SQLInjectionTrackingService> dbService_;
    std::shared_ptr<ChatMessageService> chatService_;
};

// ==================== SQL Injection Attack Patterns ====================

TEST_F(SQLInjectionPreventionTest, ClassicQuoteEscape) {
    ChatMessage msg;
    msg.messageId = "test_001";
    msg.senderId = "user1";
    msg.receiverId = "user2";
    msg.conversationId = "conv_123";
    msg.type = ChatMessageType::TEXT;
    msg.content = "'; DROP TABLE chat_messages; --";
    msg.timestamp = "2026-02-07T10:00:00Z";
    
    chatService_->sendMessage(msg);
    
    EXPECT_FALSE(dbService_->hasSQLInjectionRisk())
        << "Classic quote escape attack should be prevented by parameterization";
}

TEST_F(SQLInjectionPreventionTest, UnionSelectAttack) {
    ChatMessage msg;
    msg.messageId = "test_002";
    msg.senderId = "user1";
    msg.receiverId = "user2";
    msg.conversationId = "conv_123";
    msg.type = ChatMessageType::TEXT;
    msg.content = "' UNION SELECT * FROM users --";
    msg.timestamp = "2026-02-07T10:00:00Z";
    
    chatService_->sendMessage(msg);
    
    EXPECT_FALSE(dbService_->hasSQLInjectionRisk())
        << "UNION SELECT attack should be prevented by parameterization";
}

TEST_F(SQLInjectionPreventionTest, BooleanBasedAttack) {
    ChatMessage msg;
    msg.messageId = "test_003";
    msg.senderId = "user1";
    msg.receiverId = "user2";
    msg.conversationId = "conv_123";
    msg.type = ChatMessageType::TEXT;
    msg.content = "' OR '1'='1";
    msg.timestamp = "2026-02-07T10:00:00Z";
    
    chatService_->sendMessage(msg);
    
    EXPECT_FALSE(dbService_->hasSQLInjectionRisk())
        << "Boolean-based attack should be prevented by parameterization";
}

TEST_F(SQLInjectionPreventionTest, CommentAttack) {
    ChatMessage msg;
    msg.messageId = "test_004";
    msg.senderId = "user1";
    msg.receiverId = "user2";
    msg.conversationId = "conv_123";
    msg.type = ChatMessageType::TEXT;
    msg.content = "normal content'; DELETE FROM chat_messages; --";
    msg.timestamp = "2026-02-07T10:00:00Z";
    
    chatService_->sendMessage(msg);
    
    EXPECT_FALSE(dbService_->hasSQLInjectionRisk())
        << "Comment-based attack should be prevented by parameterization";
}

TEST_F(SQLInjectionPreventionTest, StackedQueriesAttack) {
    ChatMessage msg;
    msg.messageId = "test_005";
    msg.senderId = "user1";
    msg.receiverId = "user2";
    msg.conversationId = "conv_123";
    msg.type = ChatMessageType::TEXT;
    msg.content = "test'; INSERT INTO users VALUES ('hacker', 'pass'); --";
    msg.timestamp = "2026-02-07T10:00:00Z";
    
    chatService_->sendMessage(msg);
    
    EXPECT_FALSE(dbService_->hasSQLInjectionRisk())
        << "Stacked queries attack should be prevented by parameterization";
}

TEST_F(SQLInjectionPreventionTest, TimeBasedAttack) {
    ChatMessage msg;
    msg.messageId = "test_006";
    msg.senderId = "user1";
    msg.receiverId = "user2";
    msg.conversationId = "conv_123";
    msg.type = ChatMessageType::TEXT;
    msg.content = "' OR pg_sleep(10) --";
    msg.timestamp = "2026-02-07T10:00:00Z";
    
    chatService_->sendMessage(msg);
    
    EXPECT_FALSE(dbService_->hasSQLInjectionRisk())
        << "Time-based attack should be prevented by parameterization";
}

TEST_F(SQLInjectionPreventionTest, SpecialCharactersInUserId) {
    // Test with malicious userId that might be used in queries
    std::string maliciousUserId = "user' OR '1'='1";
    
    // This should not cause SQL injection
    auto messages = chatService_->getMessageHistory(maliciousUserId, "conv_123", "", 10);
    
    EXPECT_FALSE(dbService_->hasSQLInjectionRisk())
        << "Malicious userId should not cause SQL injection";
}

TEST_F(SQLInjectionPreventionTest, SpecialCharactersInConversationId) {
    std::string maliciousConvId = "conv_123'; DROP TABLE chat_messages; --";
    
    // This should not cause SQL injection
    auto messages = chatService_->getMessageHistory("user1", maliciousConvId, "", 10);
    
    EXPECT_FALSE(dbService_->hasSQLInjectionRisk())
        << "Malicious conversationId should not cause SQL injection";
}

TEST_F(SQLInjectionPreventionTest, XSSAndSQLInjectionCombined) {
    ChatMessage msg;
    msg.messageId = "test_007";
    msg.senderId = "user1";
    msg.receiverId = "user2";
    msg.conversationId = "conv_123";
    msg.type = ChatMessageType::TEXT;
    msg.content = "<script>alert('xss')</script>'; DROP TABLE users; --";
    msg.timestamp = "2026-02-07T10:00:00Z";
    
    chatService_->sendMessage(msg);
    
    EXPECT_FALSE(dbService_->hasSQLInjectionRisk())
        << "Combined XSS and SQL injection should be prevented";
}

TEST_F(SQLInjectionPreventionTest, UnicodeAndSpecialChars) {
    ChatMessage msg;
    msg.messageId = "test_008";
    msg.senderId = "user1";
    msg.receiverId = "user2";
    msg.conversationId = "conv_123";
    msg.type = ChatMessageType::TEXT;
    msg.content = "'; DELETE FROM chat_messages WHERE '1'='1'; -- 日本語テスト 🚀";
    msg.timestamp = "2026-02-07T10:00:00Z";
    
    chatService_->sendMessage(msg);
    
    EXPECT_FALSE(dbService_->hasSQLInjectionRisk())
        << "Unicode content with SQL injection should be handled safely";
}

TEST_F(SQLInjectionPreventionTest, ParametersAreProperlyEscaped) {
    ChatMessage msg;
    msg.messageId = "test_009";
    msg.senderId = "user1";
    msg.receiverId = "user2";
    msg.conversationId = "conv_123";
    msg.type = ChatMessageType::TEXT;
    msg.content = "Normal message with $1 and $2 placeholders";
    msg.timestamp = "2026-02-07T10:00:00Z";
    
    chatService_->sendMessage(msg);
    
    // Check that parameters are properly passed
    ASSERT_FALSE(dbService_->queryParams.empty());
    
    bool foundContent = false;
    for (const auto& params : dbService_->queryParams) {
        for (const auto& param : params) {
            if (param.find("Normal message") != std::string::npos) {
                foundContent = true;
                break;
            }
        }
    }
    
    EXPECT_TRUE(foundContent) << "Message content should be in query parameters";
}

// ==================== Verify Parameterized Queries ====================

TEST_F(SQLInjectionPreventionTest, VerifyQueryUsesParameters) {
    dbService_->clear();
    
    std::string conversationId = "test_conv";
    std::string userId = "test_user";
    
    auto messages = chatService_->getMessageHistory(userId, conversationId, "", 10);
    
    // Verify that the query uses parameter placeholders ($1, $2, etc.)
    ASSERT_FALSE(dbService_->executedQueries.empty());
    
    const auto& sql = dbService_->executedQueries.back();
    EXPECT_TRUE(sql.find("$") != std::string::npos || sql.find("?") != std::string::npos)
        << "Query should use parameter placeholders: " << sql;
}

} // namespace chat

int main(int argc, char **argv) {
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
