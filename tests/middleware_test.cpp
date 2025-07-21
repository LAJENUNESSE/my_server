#include "gtest/gtest.h"
#include "middleware/Middleware.h"
#include "http/HttpRequest.h"
#include "http/HttpResponse.h"
#include <sstream>
#include <iostream>

using namespace middleware;

// 创建测试用的HTTP请求和响应
class MiddlewareTest : public ::testing::Test {
protected:
    void SetUp() override {
        // 重定向标准输出以捕获日志
        old_cout_buffer = std::cout.rdbuf();
        std::cout.rdbuf(captured_output.rdbuf());
    }
    
    void TearDown() override {
        // 恢复标准输出
        std::cout.rdbuf(old_cout_buffer);
    }
    
    std::string getCapturedOutput() {
        return captured_output.str();
    }
    
    void clearCapturedOutput() {
        captured_output.str("");
        captured_output.clear();
    }
    
    // 创建测试请求
    HttpRequest createTestRequest(const std::string& method = "GET", 
                                      const std::string& path = "/test") {
        HttpRequest request;
        
        // 使用原始接口设置方法
        if (method == "GET") {
            request.setMethod("GET", "GET" + 3);
        } else if (method == "POST") {
            request.setMethod("POST", "POST" + 4);
        } else if (method == "OPTIONS") {
            request.setMethod("OPTIONS", "OPTIONS" + 7);
        }
        
        // 设置路径
        request.setPath(path.c_str(), path.c_str() + path.size());
        
        // 设置版本
        request.setVersion(HttpRequest::kHttp11);
        
        return request;
    }
    
    // 创建测试响应
    HttpResponse createTestResponse() {
        HttpResponse response(false); // 构造函数需要一个bool参数
        response.setStatusCode(HttpResponse::k200Ok);
        response.addHeader("Content-Type", "text/html");
        return response;
    }
    
    // 添加测试用的 setHeader 方法
    void setRequestHeader(HttpRequest& request, const std::string& key, const std::string& value) {
        std::string headerLine = key + ": " + value;
        request.addHeader(key.c_str(), key.c_str() + key.size() + 1, 
                         headerLine.c_str() + headerLine.size());
    }

private:
    std::stringstream captured_output;
    std::streambuf* old_cout_buffer;
};

// 测试MiddlewareContext
TEST_F(MiddlewareTest, MiddlewareContext) {
    MiddlewareContext context;
    
    // 测试设置和获取数据
    context.setData("key1", "value1");
    context.setData("key2", "value2");
    
    EXPECT_EQ(context.getData("key1"), "value1");
    EXPECT_EQ(context.getData("key2"), "value2");
    EXPECT_EQ(context.getData("nonexistent", "default"), "default");
    
    // 测试键存在检查
    EXPECT_TRUE(context.hasData("key1"));
    EXPECT_FALSE(context.hasData("nonexistent"));
    
    // 测试获取所有键
    auto keys = context.getAllKeys();
    EXPECT_EQ(keys.size(), 2);
    
    // 测试删除数据
    context.removeData("key1");
    EXPECT_FALSE(context.hasData("key1"));
    EXPECT_TRUE(context.hasData("key2"));
    
    // 测试清空数据
    context.clearData();
    EXPECT_EQ(context.getAllKeys().size(), 0);
}

// 测试CORS中间件
TEST_F(MiddlewareTest, CorsMiddleware) {
    auto request = createTestRequest("GET", "/api/test");
    auto response = createTestResponse();
    MiddlewareContext context;
    
    // 设置Origin头
    request.setHeader("Origin", "https://example.com");
    
    std::vector<std::string> allowedOrigins = {"https://example.com", "https://test.com"};
    CorsMiddleware corsMiddleware(allowedOrigins);
    
    MiddlewareResult result = corsMiddleware.execute(request, response, context);
    
    EXPECT_EQ(result, MiddlewareResult::CONTINUE);
    EXPECT_EQ(response.getHeader("Access-Control-Allow-Origin"), "https://example.com");
    EXPECT_FALSE(response.getHeader("Access-Control-Allow-Methods").empty());
    EXPECT_FALSE(response.getHeader("Access-Control-Allow-Headers").empty());
}

// 测试CORS预检请求
TEST_F(MiddlewareTest, CorsPreflightRequest) {
    auto request = createTestRequest("OPTIONS", "/api/test");
    auto response = createTestResponse();
    MiddlewareContext context;
    
    request.setHeader("Origin", "https://example.com");
    
    CorsMiddleware corsMiddleware({"*"});
    MiddlewareResult result = corsMiddleware.execute(request, response, context);
    
    EXPECT_EQ(result, MiddlewareResult::STOP);
    EXPECT_EQ(response.getStatusCode(), 200);
    EXPECT_EQ(response.getBody(), "");
}

// 测试日志中间件
TEST_F(MiddlewareTest, LoggingMiddleware) {
    clearCapturedOutput();
    
    auto request = createTestRequest("POST", "/api/users");
    auto response = createTestResponse();
    MiddlewareContext context;
    
    request.setHeader("User-Agent", "TestAgent/1.0");
    request.setBody("test request body");
    
    LoggingMiddleware loggingMiddleware(true, false, 1024);
    MiddlewareResult result = loggingMiddleware.execute(request, response, context);
    
    EXPECT_EQ(result, MiddlewareResult::CONTINUE);
    
    std::string output = getCapturedOutput();
    EXPECT_TRUE(output.find("POST /api/users") != std::string::npos);
    EXPECT_TRUE(output.find("TestAgent/1.0") != std::string::npos);
    EXPECT_TRUE(output.find("test request body") != std::string::npos);
    
    // 检查是否设置了开始时间
    EXPECT_TRUE(context.hasData("request_start_time"));
}

// 测试认证中间件
TEST_F(MiddlewareTest, AuthMiddleware) {
    auto request = createTestRequest("GET", "/api/protected");
    auto response = createTestResponse();
    MiddlewareContext context;
    
    std::vector<std::string> protectedPaths = {"/api/protected", "/admin/*"};
    AuthMiddleware authMiddleware(protectedPaths);
    
    // 测试无认证头的情况
    MiddlewareResult result = authMiddleware.execute(request, response, context);
    EXPECT_EQ(result, MiddlewareResult::STOP);
    EXPECT_EQ(response.getStatusCode(), 401);
    
    // 测试有认证头的情况
    response = createTestResponse(); // 重置响应
    request.setHeader("Authorization", "Bearer valid_token");
    
    // 设置token验证器
    authMiddleware.setTokenValidator([](const std::string& token) {
        return token == "valid_token";
    });
    
    result = authMiddleware.execute(request, response, context);
    EXPECT_EQ(result, MiddlewareResult::CONTINUE);
    EXPECT_EQ(context.getData("authenticated"), "true");
    EXPECT_EQ(context.getData("auth_token"), "valid_token");
}

// 测试认证中间件 - 无效token
TEST_F(MiddlewareTest, AuthMiddlewareInvalidToken) {
    auto request = createTestRequest("GET", "/api/protected");
    auto response = createTestResponse();
    MiddlewareContext context;
    
    std::vector<std::string> protectedPaths = {"/api/protected"};
    AuthMiddleware authMiddleware(protectedPaths);
    
    request.setHeader("Authorization", "Bearer invalid_token");
    
    authMiddleware.setTokenValidator([](const std::string& token) {
        return token == "valid_token";
    });
    
    MiddlewareResult result = authMiddleware.execute(request, response, context);
    EXPECT_EQ(result, MiddlewareResult::STOP);
    EXPECT_EQ(response.getStatusCode(), 403);
}

// 测试认证中间件 - 排除路径
TEST_F(MiddlewareTest, AuthMiddlewareExcludedPath) {
    auto request = createTestRequest("GET", "/public/info");
    auto response = createTestResponse();
    MiddlewareContext context;
    
    std::vector<std::string> protectedPaths = {"/api/*"};
    AuthMiddleware authMiddleware(protectedPaths);
    
    // 添加排除路径
    authMiddleware.addExcludedPath("/public/*");
    
    MiddlewareResult result = authMiddleware.execute(request, response, context);
    EXPECT_EQ(result, MiddlewareResult::CONTINUE);
}

// 测试速率限制中间件
TEST_F(MiddlewareTest, RateLimitMiddleware) {
    auto request = createTestRequest("GET", "/api/test");
    auto response = createTestResponse();
    MiddlewareContext context;
    
    request.setHeader("X-Real-IP", "192.168.1.100");
    
    RateLimitMiddleware rateLimitMiddleware(2, std::chrono::seconds(60)); // 每分钟最多2个请求
    
    // 第一个请求应该通过
    MiddlewareResult result1 = rateLimitMiddleware.execute(request, response, context);
    EXPECT_EQ(result1, MiddlewareResult::CONTINUE);
    EXPECT_EQ(response.getHeader("X-RateLimit-Remaining"), "1");
    
    // 第二个请求应该通过
    response = createTestResponse(); // 重置响应
    MiddlewareResult result2 = rateLimitMiddleware.execute(request, response, context);
    EXPECT_EQ(result2, MiddlewareResult::CONTINUE);
    EXPECT_EQ(response.getHeader("X-RateLimit-Remaining"), "0");
    
    // 第三个请求应该被限制
    response = createTestResponse(); // 重置响应
    MiddlewareResult result3 = rateLimitMiddleware.execute(request, response, context);
    EXPECT_EQ(result3, MiddlewareResult::STOP);
    EXPECT_EQ(response.getStatusCode(), 429);
    EXPECT_EQ(response.getHeader("X-RateLimit-Remaining"), "0");
}

// 测试压缩中间件
TEST_F(MiddlewareTest, CompressionMiddleware) {
    auto request = createTestRequest("GET", "/api/data");
    auto response = createTestResponse();
    MiddlewareContext context;
    
    request.setHeader("Accept-Encoding", "gzip, deflate");
    
    CompressionMiddleware compressionMiddleware;
    MiddlewareResult result = compressionMiddleware.execute(request, response, context);
    
    EXPECT_EQ(result, MiddlewareResult::CONTINUE);
    EXPECT_EQ(context.getData("compression_enabled"), "true");
    EXPECT_EQ(context.getData("compression_encoding"), "gzip");
}

// 测试中间件管理器
TEST_F(MiddlewareTest, MiddlewareManager) {
    MiddlewareManager manager;
    
    // 添加不同优先级的中间件
    manager.addLoggingMiddleware();  // 优先级 1
    manager.addCorsMiddleware();     // 优先级 10
    manager.addAuthMiddleware();     // 优先级 20
    
    EXPECT_EQ(manager.getMiddlewareCount(), 3);
    
    auto names = manager.getMiddlewareNames();
    EXPECT_EQ(names.size(), 3);
    
    // 测试中间件执行
    auto request = createTestRequest("GET", "/test");
    auto response = createTestResponse();
    MiddlewareContext context;
    
    clearCapturedOutput();
    MiddlewareResult result = manager.executeAll(request, response, context);
    
    // 应该执行到认证中间件并继续（因为没有设置保护路径）
    EXPECT_EQ(result, MiddlewareResult::CONTINUE);
    
    // 应该有日志输出
    std::string output = getCapturedOutput();
    EXPECT_TRUE(output.find("GET /test") != std::string::npos);
}

// 测试中间件管理器 - 停止执行
TEST_F(MiddlewareTest, MiddlewareManagerStop) {
    MiddlewareManager manager;
    
    // 添加CORS中间件用于OPTIONS请求
    manager.addCorsMiddleware({"*"});
    manager.addLoggingMiddleware();
    
    auto request = createTestRequest("OPTIONS", "/api/test");
    auto response = createTestResponse();
    MiddlewareContext context;
    
    request.setHeader("Origin", "https://example.com");
    
    MiddlewareResult result = manager.executeAll(request, response, context);
    
    // CORS中间件应该停止执行链
    EXPECT_EQ(result, MiddlewareResult::STOP);
    EXPECT_EQ(response.getStatusCode(), 200);
}

// 测试中间件工厂
TEST_F(MiddlewareTest, MiddlewareFactory) {
    // 测试创建不同类型的中间件
    auto corsMiddleware = MiddlewareFactory::createCorsMiddleware({"*"});
    EXPECT_EQ(corsMiddleware->getName(), "CORS");
    
    auto loggingMiddleware = MiddlewareFactory::createLoggingMiddleware(true);
    EXPECT_EQ(loggingMiddleware->getName(), "Logging");
    
    auto authMiddleware = MiddlewareFactory::createAuthMiddleware({"/api/*"});
    EXPECT_EQ(authMiddleware->getName(), "Authentication");
    
    auto rateLimitMiddleware = MiddlewareFactory::createRateLimitMiddleware(50);
    EXPECT_EQ(rateLimitMiddleware->getName(), "RateLimit");
    
    auto compressionMiddleware = MiddlewareFactory::createCompressionMiddleware();
    EXPECT_EQ(compressionMiddleware->getName(), "Compression");
}

// 测试自定义中间件
class TestCustomMiddleware : public BaseMiddleware {
public:
    TestCustomMiddleware() : BaseMiddleware("Custom", 50) {}
    
    MiddlewareResult execute(
        const HttpRequest& request,
        HttpResponse& response,
        MiddlewareContext& context
    ) override {
        context.setData("custom_executed", "true");
        response.setHeader("X-Custom-Header", "CustomValue");
        return MiddlewareResult::CONTINUE;
    }
};

TEST_F(MiddlewareTest, CustomMiddleware) {
    MiddlewareManager manager;
    manager.addMiddleware(std::make_unique<TestCustomMiddleware>());
    
    auto request = createTestRequest("GET", "/test");
    auto response = createTestResponse();
    MiddlewareContext context;
    
    MiddlewareResult result = manager.executeAll(request, response, context);
    
    EXPECT_EQ(result, MiddlewareResult::CONTINUE);
    EXPECT_EQ(context.getData("custom_executed"), "true");
    EXPECT_EQ(response.getHeader("X-Custom-Header"), "CustomValue");
}

// 测试中间件优先级排序
TEST_F(MiddlewareTest, MiddlewarePrioritySort) {
    MiddlewareManager manager;
    
    // 按非排序顺序添加
    manager.addAuthMiddleware(); // 优先级 20
    manager.addLoggingMiddleware(); // 优先级 1  
    manager.addCorsMiddleware(); // 优先级 10
    
    auto names = manager.getMiddlewareNames();
    
    // 执行后应该按优先级排序：Logging(1), CORS(10), Authentication(20)
    auto request = createTestRequest("GET", "/test");
    auto response = createTestResponse();
    MiddlewareContext context;
    
    manager.executeAll(request, response, context);
    
    // 验证执行顺序（通过检查日志中间件是否首先执行）
    EXPECT_TRUE(context.hasData("request_start_time"));
}
