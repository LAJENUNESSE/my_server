#include "gtest/gtest.h"
#include "base/BusinessService.h"
#include "net/TcpServer.h"
#include "net/EventLoop.h"
#include "http/HttpRequest.h"
#include "http/HttpResponse.h"
#include "nlohmann/json.hpp"
#include <thread>
#include <chrono>
#include <future>
#include <set>

class BusinessThreadPoolTest : public ::testing::Test {
protected:
    void SetUp() override {
        authService_ = std::make_unique<UserAuthService>();
    }
    
    HttpRequest createLoginRequest(const std::string& username, const std::string& password) {
        HttpRequest request;
        request.setMethod("POST", "POST" + 4);
        request.setPath("/api/login", "/api/login" + 10);
        request.setVersion(HttpRequest::kHttp11);
        
        // 构造JSON请求体
        nlohmann::json jsonBody;
        jsonBody["username"] = username;
        jsonBody["password"] = password;
        request.setBody(jsonBody.dump());
        
        // 设置Content-Type头
        std::string headerLine = "Content-Type: application/json";
        request.addHeader("Content-Type", "Content-Type" + 13, headerLine.c_str() + headerLine.size());
        
        return request;
    }
    
    std::unique_ptr<UserAuthService> authService_;
};

// 测试用户认证服务
TEST_F(BusinessThreadPoolTest, UserAuthServiceValidCredentials) {
    auto request = createLoginRequest("admin", "123456");
    HttpResponse response(false);
    
    bool result = authService_->handleRequest(request, response);
    
    EXPECT_TRUE(result);
    EXPECT_EQ(response.statusCode(), HttpResponse::k200Ok);
    
    // 解析响应JSON
    nlohmann::json responseJson = nlohmann::json::parse(response.body());
    EXPECT_EQ(responseJson["status"], "success");
    EXPECT_TRUE(responseJson.contains("token"));
    EXPECT_FALSE(responseJson["token"].get<std::string>().empty());
}

TEST_F(BusinessThreadPoolTest, UserAuthServiceInvalidCredentials) {
    auto request = createLoginRequest("invalid", "wrong");
    HttpResponse response(false);
    
    bool result = authService_->handleRequest(request, response);
    
    EXPECT_TRUE(result); // 处理成功，但认证失败
    EXPECT_EQ(response.statusCode(), HttpResponse::k401Unauthorized);
    
    nlohmann::json responseJson = nlohmann::json::parse(response.body());
    EXPECT_EQ(responseJson["status"], "error");
}

TEST_F(BusinessThreadPoolTest, UserAuthServiceInvalidJson) {
    HttpRequest request;
    request.setMethod("POST", "POST" + 4);
    request.setPath("/api/login", "/api/login" + 10);
    request.setVersion(HttpRequest::kHttp11);
    request.setBody("invalid json");
    
    // 设置Content-Type头
    std::string headerLine = "Content-Type: application/json";
    request.addHeader("Content-Type", "Content-Type" + 13, headerLine.c_str() + headerLine.size());
    
    HttpResponse response(false);
    
    bool result = authService_->handleRequest(request, response);
    
    EXPECT_FALSE(result);
    EXPECT_EQ(response.statusCode(), HttpResponse::k400BadRequest);
}

// 测试TcpServer业务线程池功能
TEST_F(BusinessThreadPoolTest, TcpServerBusinessThreadPool) {
    EventLoop loop;
    InetAddress addr(9999); // 使用不同端口避免冲突
    TcpServer server(&loop, addr, "TestServer");
    
    // 测试设置业务线程池
    EXPECT_NO_THROW(server.setBusinessThreadNum(2));
    
    // 测试提交任务
    std::promise<int> promise;
    auto future = promise.get_future();
    
    server.setBusinessThreadNum(2); // 初始化线程池
    
    auto taskFuture = server.submitBusinessTask([&promise]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        promise.set_value(42);
        return 100;
    });
    
    // 验证任务执行
    EXPECT_EQ(future.wait_for(std::chrono::seconds(1)), std::future_status::ready);
    EXPECT_EQ(future.get(), 42);
    
    // 验证任务返回值
    EXPECT_EQ(taskFuture.wait_for(std::chrono::seconds(1)), std::future_status::ready);
    EXPECT_EQ(taskFuture.get(), 100);
}

// 测试业务线程池性能
TEST_F(BusinessThreadPoolTest, BusinessThreadPoolPerformance) {
    EventLoop loop;
    InetAddress addr(9998);
    TcpServer server(&loop, addr, "PerfTestServer");
    
    server.setBusinessThreadNum(4);
    
    const int taskCount = 10;
    std::vector<std::future<int>> futures;
    
    auto startTime = std::chrono::high_resolution_clock::now();
    
    // 提交多个任务
    for (int i = 0; i < taskCount; ++i) {
        auto future = server.submitBusinessTask([i]() {
            // 模拟一些工作
            int result = 0;
            for (int j = 0; j < 1000; ++j) {
                result += i * j;
            }
            return result;
        });
        futures.push_back(std::move(future));
    }
    
    // 等待所有任务完成
    for (auto& future : futures) {
        EXPECT_EQ(future.wait_for(std::chrono::seconds(1)), std::future_status::ready);
        EXPECT_GE(future.get(), 0); // 结果应该非负
    }
    
    auto endTime = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime);
    
    // 任务应该在合理时间内完成
    EXPECT_LT(duration.count(), 1000); // 小于1秒
    
    std::cout << "Completed " << taskCount << " tasks in " << duration.count() << "ms" << std::endl;
}

// 测试无业务线程池时的回退行为
TEST_F(BusinessThreadPoolTest, NoBusinessThreadPoolFallback) {
    EventLoop loop;
    InetAddress addr(9997);
    TcpServer server(&loop, addr, "FallbackTestServer");
    
    // 不设置业务线程池
    
    auto request = createLoginRequest("admin", "123456");
    HttpResponse response(false);
    
    bool callbackExecuted = false;
    
    // 测试executeBusinessAsync在没有线程池时的行为
    server.executeBusinessAsync(request, &response, 
        [&callbackExecuted](const HttpRequest& req, HttpResponse* resp, std::function<void()> ioCallback) {
            callbackExecuted = true;
            // 直接处理请求
            UserAuthService service;
            service.handleRequest(req, *resp);
            ioCallback();
        });
    
    EXPECT_TRUE(callbackExecuted);
    EXPECT_EQ(response.statusCode(), HttpResponse::k200Ok);
}

// 测试token生成的唯一性
TEST_F(BusinessThreadPoolTest, TokenUniqueness) {
    std::set<std::string> tokens;
    
    for (int i = 0; i < 10; ++i) {
        auto request = createLoginRequest("admin", "123456");
        HttpResponse response(false);
        
        authService_->handleRequest(request, response);
        
        nlohmann::json responseJson = nlohmann::json::parse(response.body());
        std::string token = responseJson["token"];
        
        // 每个token都应该是唯一的
        EXPECT_TRUE(tokens.find(token) == tokens.end()) << "Duplicate token generated: " << token;
        tokens.insert(token);
    }
}
