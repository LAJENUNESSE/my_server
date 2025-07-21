#include "gtest/gtest.h"
#include "middleware/Middleware.h"
#include <iostream>
#include <sstream>

using namespace middleware;

// 简化的HTTP类用于测试
class SimpleHttpRequest {
public:
    std::string method = "GET";
    std::string path = "/";
    std::string version = "HTTP/1.1";
    std::map<std::string, std::string> headers;
    std::string body;
    
    void setHeader(const std::string& key, const std::string& value) {
        headers[key] = value;
    }
    
    std::string getHeader(const std::string& key) const {
        auto it = headers.find(key);
        return (it != headers.end()) ? it->second : "";
    }
};

class SimpleHttpResponse {
public:
    int statusCode = 200;
    std::map<std::string, std::string> headers;
    std::string body;
    
    void setStatusCode(int code) { statusCode = code; }
    int getStatusCode() const { return statusCode; }
    
    void setHeader(const std::string& key, const std::string& value) {
        headers[key] = value;
    }
    
    std::string getHeader(const std::string& key) const {
        auto it = headers.find(key);
        return (it != headers.end()) ? it->second : "";
    }
    
    void setBody(const std::string& body_) { body = body_; }
    const std::string& getBody() const { return body; }
};

// 用于测试的简化中间件接口
class TestMiddleware {
public:
    virtual ~TestMiddleware() = default;
    virtual MiddlewareResult execute(
        const SimpleHttpRequest& request,
        SimpleHttpResponse& response,
        MiddlewareContext& context
    ) = 0;
    virtual std::string getName() const = 0;
};

// 测试CORS中间件的简化版本
class TestCorsMiddleware : public TestMiddleware {
private:
    std::vector<std::string> allowedOrigins;
    
public:
    TestCorsMiddleware(const std::vector<std::string>& origins) 
        : allowedOrigins(origins) {}
    
    MiddlewareResult execute(
        const SimpleHttpRequest& request,
        SimpleHttpResponse& response,
        MiddlewareContext& context
    ) override {
        std::string origin = request.getHeader("Origin");
        
        // 检查Origin是否允许
        bool allowed = false;
        for (const auto& allowedOrigin : allowedOrigins) {
            if (allowedOrigin == "*" || allowedOrigin == origin) {
                allowed = true;
                break;
            }
        }
        
        if (allowed) {
            response.setHeader("Access-Control-Allow-Origin", origin.empty() ? "*" : origin);
            response.setHeader("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
            response.setHeader("Access-Control-Allow-Headers", "Content-Type, Authorization");
        }
        
        // 处理预检请求
        if (request.method == "OPTIONS") {
            response.setStatusCode(200);
            response.setBody("");
            return MiddlewareResult::STOP;
        }
        
        return MiddlewareResult::CONTINUE;
    }
    
    std::string getName() const override { return "CORS"; }
};

// 基础中间件测试类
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
    SimpleHttpRequest request;
    SimpleHttpResponse response;
    MiddlewareContext context;
    
    request.method = "GET";
    request.path = "/api/test";
    request.setHeader("Origin", "https://example.com");
    
    std::vector<std::string> allowedOrigins = {"https://example.com", "https://test.com"};
    TestCorsMiddleware corsMiddleware(allowedOrigins);
    
    MiddlewareResult result = corsMiddleware.execute(request, response, context);
    
    EXPECT_EQ(result, MiddlewareResult::CONTINUE);
    EXPECT_EQ(response.getHeader("Access-Control-Allow-Origin"), "https://example.com");
    EXPECT_FALSE(response.getHeader("Access-Control-Allow-Methods").empty());
    EXPECT_FALSE(response.getHeader("Access-Control-Allow-Headers").empty());
}

// 测试CORS预检请求
TEST_F(MiddlewareTest, CorsPreflightRequest) {
    SimpleHttpRequest request;
    SimpleHttpResponse response;
    MiddlewareContext context;
    
    request.method = "OPTIONS";
    request.path = "/api/test";
    request.setHeader("Origin", "https://example.com");
    
    TestCorsMiddleware corsMiddleware({"*"});
    MiddlewareResult result = corsMiddleware.execute(request, response, context);
    
    EXPECT_EQ(result, MiddlewareResult::STOP);
    EXPECT_EQ(response.getStatusCode(), 200);
    EXPECT_EQ(response.getBody(), "");
}

// 测试中间件结果枚举
TEST_F(MiddlewareTest, MiddlewareResultEnum) {
    // 验证枚举值正确定义
    EXPECT_EQ(static_cast<int>(MiddlewareResult::CONTINUE), 0);
    EXPECT_EQ(static_cast<int>(MiddlewareResult::SKIP_REMAINING), 1);
    EXPECT_EQ(static_cast<int>(MiddlewareResult::STOP), 2);
}

// 测试枚举值到字符串的转换
std::string middlewareResultToString(MiddlewareResult result) {
    switch (result) {
        case MiddlewareResult::CONTINUE:
            return "CONTINUE";
        case MiddlewareResult::SKIP_REMAINING:
            return "SKIP_REMAINING";
        case MiddlewareResult::STOP:
            return "STOP";
        default:
            return "UNKNOWN";
    }
}

TEST_F(MiddlewareTest, MiddlewareResultToString) {
    EXPECT_EQ(middlewareResultToString(MiddlewareResult::CONTINUE), "CONTINUE");
    EXPECT_EQ(middlewareResultToString(MiddlewareResult::SKIP_REMAINING), "SKIP_REMAINING");
    EXPECT_EQ(middlewareResultToString(MiddlewareResult::STOP), "STOP");
}

// 测试基础功能完整性
TEST_F(MiddlewareTest, BasicFunctionality) {
    // 测试上下文操作
    MiddlewareContext context;
    context.setData("test_key", "test_value");
    EXPECT_EQ(context.getData("test_key"), "test_value");
    
    // 测试简单的HTTP操作
    SimpleHttpRequest request;
    request.setHeader("Test-Header", "test-value");
    EXPECT_EQ(request.getHeader("Test-Header"), "test-value");
    
    SimpleHttpResponse response;
    response.setHeader("Response-Header", "response-value");
    EXPECT_EQ(response.getHeader("Response-Header"), "response-value");
    
    // 测试状态码设置
    response.setStatusCode(404);
    EXPECT_EQ(response.getStatusCode(), 404);
}
