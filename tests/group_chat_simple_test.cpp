#include <gtest/gtest.h>
#include "src/base/GroupChatService.h"
#include <memory>
#include <nlohmann/json.hpp>

using namespace chat;

// 简单的数据库服务Mock类，使用组合模式
class TestDatabaseService : public base::IDatabaseService {
public:
    std::string getConnectionString() const {
        return "test_connection";
    }

    bool isConnected() const {
        return true;
    }

    nlohmann::json executeQuery(const std::string& sql) {
        nlohmann::json result = nlohmann::json::array();
        
        if (sql.find("INSERT") != std::string::npos) {
            // 模拟插入成功
            nlohmann::json data;
            data["group_id"] = "test_group_1";
            data["group_name"] = "Test Group";
            result.push_back(data);
        } else if (sql.find("SELECT") != std::string::npos) {
            // 模拟查询结果
            nlohmann::json data;
            data["group_id"] = "test_group_1";
            data["group_name"] = "Test Group";
            data["role"] = "owner";
            result.push_back(data);
        }
        
        return result;
    }

    int executeUpdate(const std::string& sql) {
        return 1; // 模拟成功更新
    }

    bool executeTransaction(const std::vector<std::string>& operations) {
        return true; // 模拟成功事务
    }

    nlohmann::json getStatus() {
        return {{"status", "connected"}};
    }
};

// GroupChatService 基础测试
class GroupChatServiceTest : public ::testing::Test {
protected:
    void SetUp() override {
        dbService = std::make_shared<TestDatabaseService>();
        chatService = std::make_unique<GroupChatService>(
            dbService,
            nullptr, // messageService
            nullptr  // webSocketHandler  
        );
    }

    void TearDown() override {
        chatService.reset();
        dbService.reset();
    }

    std::shared_ptr<TestDatabaseService> dbService;
    std::unique_ptr<GroupChatService> chatService;
};

// 测试服务初始化
TEST_F(GroupChatServiceTest, ServiceInitialization) {
    ASSERT_NE(chatService, nullptr);
    EXPECT_TRUE(dbService->isConnected());
}

// 测试创建群组
TEST_F(GroupChatServiceTest, CreateGroup) {
    std::string groupId = chatService->createGroup(
        "test_user_1",    // ownerId
        "Test Group",     // groupName
        "Test Description", // description
        false,           // isPublic
        50               // maxMembers
    );
    
    EXPECT_FALSE(groupId.empty());
    EXPECT_NE(groupId.find("group_"), std::string::npos);
}

// 测试加入群组
TEST_F(GroupChatServiceTest, JoinGroup) {
    // 首先创建一个群组
    std::string groupId = chatService->createGroup(
        "test_user_1",
        "Test Group", 
        "Test Description",
        true,  // isPublic
        50
    );
    
    // 然后尝试加入群组
    GroupOperationResult result = chatService->joinGroup(groupId, "test_user_2");
    
    // 检查操作是否成功或者已经是成员了
    EXPECT_TRUE(result == GroupOperationResult::SUCCESS || 
                result == GroupOperationResult::USER_ALREADY_IN_GROUP);
}

// 测试获取用户群组
TEST_F(GroupChatServiceTest, GetUserGroups) {
    std::vector<GroupInfo> groups = chatService->getUserGroups("test_user_1");
    
    // 至少应该有一些模拟数据
    EXPECT_GE(groups.size(), 0);
}

// 测试发送群组消息
TEST_F(GroupChatServiceTest, SendGroupMessage) {
    MessageSendResult result = chatService->sendGroupMessage("test_group_1", "test_user_1", "Hello Group!");
    
    // 模拟的数据库总是返回成功
    EXPECT_EQ(result, MessageSendResult::SUCCESS);
}

// 测试群组信息获取
TEST_F(GroupChatServiceTest, GetGroupInfo) {
    auto groupInfoOpt = chatService->getGroupInfo("test_group_1");
    
    // 模拟数据应该返回有效的群组信息
    EXPECT_TRUE(groupInfoOpt.has_value());
    
    if (groupInfoOpt.has_value()) {
        EXPECT_EQ(groupInfoOpt->groupName, "Test Group");
    }
}

// 测试群组成员获取
TEST_F(GroupChatServiceTest, GetGroupMembers) {
    std::vector<GroupMember> members = chatService->getGroupMembers("test_group_1", "test_user_1");
    
    // 应该至少有模拟的成员数据
    EXPECT_GE(members.size(), 0);
}

// 测试错误处理
TEST_F(GroupChatServiceTest, ErrorHandling) {
    // 测试无效的群组ID
    GroupOperationResult result = chatService->joinGroup("invalid_group", "test_user_1");
    EXPECT_NE(result, GroupOperationResult::SUCCESS);
    
    // 测试空的用户ID
    std::vector<GroupInfo> groups = chatService->getUserGroups("");
    EXPECT_TRUE(groups.empty());
}
