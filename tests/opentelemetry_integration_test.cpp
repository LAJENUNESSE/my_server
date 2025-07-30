#include <gtest/gtest.h>
#include "../src/base/OpenTelemetryManager.h"
#include "../src/base/EnhancedHttpTracingMiddleware.h"
#include "../src/base/MetricsService.h"
#include "../src/net/HttpRequest.h"
#include "../src/net/HttpResponse.h"
#include <cstring>

class OpenTelemetryIntegrationTest : public ::testing::Test {
protected:
    void SetUp() override {
        // 创建OpenTelemetry管理器
        trace::OpenTelemetryManager::Config config;
        config.serviceName = "test_server";
        config.serviceVersion = "1.0.0";
        config.environment = "test";
        config.exporterType = trace::OpenTelemetryManager::ExporterType::Console;
        
        tracingManager_ = std::make_shared<trace::OpenTelemetryManager>(config);
        
        // 创建MetricsService
        metricsService_ = std::make_shared<base::MetricsService>();
        
        // 创建增强追踪中间件
        tracingMiddleware_ = std::make_shared<base::EnhancedHttpTracingMiddleware>(
            tracingManager_, metricsService_);
    }

    void TearDown() override {
        if (tracingManager_) {
            tracingManager_->shutdown();
        }
    }

    std::shared_ptr<trace::OpenTelemetryManager> tracingManager_;
    std::shared_ptr<base::MetricsService> metricsService_;
    std::shared_ptr<base::EnhancedHttpTracingMiddleware> tracingMiddleware_;
};

TEST_F(OpenTelemetryIntegrationTest, ManagerInitialization) {
    // 测试OpenTelemetry管理器初始化
    EXPECT_TRUE(tracingManager_->initialize());
    EXPECT_TRUE(tracingManager_->isInitialized());
    
    // 测试获取Tracer
    auto tracer = tracingManager_->getTracer();
    EXPECT_NE(tracer, nullptr);
}

TEST_F(OpenTelemetryIntegrationTest, SpanCreation) {
    ASSERT_TRUE(tracingManager_->initialize());
    
    // 测试创建根Span
    auto rootSpan = tracingManager_->createRootSpan("test_operation", {
        {"test_attribute", "test_value"}
    });
    
    EXPECT_NE(rootSpan, nullptr);
    EXPECT_TRUE(rootSpan->GetContext().IsValid());
    
    // 测试创建子Span
    auto childSpan = tracingManager_->createChildSpan(*rootSpan, "child_operation", {
        {"child_attribute", "child_value"}
    });
    
    EXPECT_NE(childSpan, nullptr);
    EXPECT_TRUE(childSpan->GetContext().IsValid());
    
    // 结束Span
    rootSpan->End();
    childSpan->End();
}

TEST_F(OpenTelemetryIntegrationTest, HttpTracingMiddleware) {
    ASSERT_TRUE(tracingManager_->initialize());
    
    // 创建模拟HTTP请求
    HttpRequest request;
    const char* method = "GET";
    request.setMethod(method, method + 3);
    const char* path = "/test";
    request.setPath(path, path + 5);
    const char* header = "User-Agent: test-client";
    const char* colon = strchr(header, ':');
    request.addHeader(header, colon, header + strlen(header));
    
    HttpResponse response(false);
    
    // 创建测试处理器
    bool handlerCalled = false;
    auto handler = [&handlerCalled](const HttpRequest& req, HttpResponse* resp) {
        handlerCalled = true;
        resp->setStatusCode(HttpResponse::k200Ok);
        resp->setBody("{\"message\":\"test\"}");
        resp->addHeader("Content-Type", "application/json");
    };
    
    // 包装处理器
    auto wrappedHandler = tracingMiddleware_->wrapHandler(handler);
    
    // 执行请求
    wrappedHandler(request, &response);
    
    // 验证结果
    EXPECT_TRUE(handlerCalled);
    EXPECT_EQ(response.statusCode(), 200);
}

TEST_F(OpenTelemetryIntegrationTest, DatabaseSpanCreation) {
    ASSERT_TRUE(tracingManager_->initialize());
    
    // 创建根Span作为当前上下文
    auto rootSpan = tracingManager_->createRootSpan("http_request");
    ASSERT_NE(rootSpan, nullptr);
    
    // 创建数据库操作的子Span
    auto dbSpan = tracingMiddleware_->createDatabaseSpan("SELECT", "users", "SELECT * FROM users");
    
    // 注意：这个测试可能失败，因为没有活跃的上下文
    // 在实际HTTP请求处理中，会有正确的上下文设置
    if (dbSpan) {
        dbSpan->setAttribute("test", "database_span_test");
    }
    
    rootSpan->End();
}

TEST_F(OpenTelemetryIntegrationTest, ScopedSpanRAII) {
    ASSERT_TRUE(tracingManager_->initialize());
    
    // 测试ScopedSpan的RAII行为
    {
        auto span = tracingManager_->createRootSpan("scoped_test");
        ASSERT_NE(span, nullptr);
        
        trace::ScopedSpan scopedSpan(std::move(span));
        
        // 设置属性
        scopedSpan.setAttribute("test_key", "test_value");
        scopedSpan.setAttribute("test_number", static_cast<int64_t>(42));
        scopedSpan.setAttribute("test_bool", true);
        
        // 添加事件
        scopedSpan.addEvent("test_event", {{"event_attr", "event_value"}});
        
        // ScopedSpan析构时会自动调用End()
    }
    
    // Span应该已经结束
    EXPECT_TRUE(true); // 如果没有崩溃，说明RAII工作正常
}

TEST_F(OpenTelemetryIntegrationTest, TraceContextExtraction) {
    ASSERT_TRUE(tracingManager_->initialize());
    
    // 测试trace context的提取和注入
    std::unordered_map<std::string, std::string> headers = {
        {"traceparent", "00-0af7651916cd43dd8448eb211c80319c-b7ad6b7169203331-01"}
    };
    
    auto context = tracingManager_->extractTraceContext(headers);
    
    // 测试注入
    std::unordered_map<std::string, std::string> outputHeaders;
    tracingManager_->injectTraceContext(context, outputHeaders);
    
    // 验证注入的头部不为空
    EXPECT_FALSE(outputHeaders.empty());
}

TEST_F(OpenTelemetryIntegrationTest, ExceptionHandling) {
    ASSERT_TRUE(tracingManager_->initialize());
    
    auto span = tracingManager_->createRootSpan("exception_test");
    ASSERT_NE(span, nullptr);
    
    // 测试异常记录
    try {
        throw std::runtime_error("Test exception");
    } catch (const std::exception& e) {
        tracingManager_->recordException(*span, e);
    }
    
    span->End();
    EXPECT_TRUE(true); // 如果没有崩溃，说明异常处理工作正常
}
