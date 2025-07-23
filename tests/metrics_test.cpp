#include <gtest/gtest.h>
#include "base/MetricsService.h"
#include "base/HttpMetricsMiddleware.h"
#include "net/HttpRequest.h"
#include "net/HttpResponse.h"
#include <memory>
#include <thread>
#include <chrono>

using namespace base;

class MetricsServiceTest : public ::testing::Test {
protected:
    void SetUp() override {
        metricsService_ = std::make_shared<MetricsService>();
    }

    std::shared_ptr<MetricsService> metricsService_;
};

TEST_F(MetricsServiceTest, CanRegisterAndRetrieveCounterMetric) {
    auto counter = metricsService_->registerCounter("test_counter", "A test counter");
    ASSERT_NE(counter, nullptr);
    
    // 初始值应该为0
    EXPECT_EQ(counter->getValue(), 0);
    
    // 增加计数
    counter->increment();
    EXPECT_EQ(counter->getValue(), 1);
    
    counter->increment(5);
    EXPECT_EQ(counter->getValue(), 6);
}

TEST_F(MetricsServiceTest, CanRegisterAndRetrieveGaugeMetric) {
    auto gauge = metricsService_->registerGauge("test_gauge", "A test gauge");
    ASSERT_NE(gauge, nullptr);
    
    // 初始值应该为0
    EXPECT_EQ(gauge->getValue(), 0);
    
    // 设置值
    gauge->set(42.5);
    EXPECT_EQ(gauge->getValue(), 42.5);
    
    // 增加和减少
    gauge->increment(10);
    EXPECT_EQ(gauge->getValue(), 52.5);
    
    gauge->decrement(5);
    EXPECT_EQ(gauge->getValue(), 47.5);
}

TEST_F(MetricsServiceTest, CanRegisterAndRetrieveHistogramMetric) {
    auto histogram = metricsService_->registerHistogram("test_histogram", "A test histogram");
    ASSERT_NE(histogram, nullptr);
    
    // 初始值
    EXPECT_EQ(histogram->getCount(), 0);
    EXPECT_EQ(histogram->getSum(), 0);
    
    // 记录一些值
    histogram->observe(10.5);
    histogram->observe(25.0);
    histogram->observe(5.2);
    
    EXPECT_EQ(histogram->getCount(), 3);
    EXPECT_DOUBLE_EQ(histogram->getSum(), 40.7);
}

TEST_F(MetricsServiceTest, GeneratesValidPrometheusOutput) {
    // 注册各种类型的指标
    auto counter = metricsService_->registerCounter("requests_total", "Total requests");
    auto gauge = metricsService_->registerGauge("active_connections", "Active connections");
    auto histogram = metricsService_->registerHistogram("request_duration", "Request duration");
    
    // 设置一些值
    counter->increment(42);
    gauge->set(7);
    histogram->observe(123.45);
    
    // 获取Prometheus格式输出
    std::string output = metricsService_->getPrometheusMetrics();
    
    // 验证输出包含必要的元素
    EXPECT_TRUE(output.find("# HELP requests_total Total requests") != std::string::npos);
    EXPECT_TRUE(output.find("# TYPE requests_total counter") != std::string::npos);
    EXPECT_TRUE(output.find("requests_total 42") != std::string::npos);
    
    EXPECT_TRUE(output.find("# HELP active_connections Active connections") != std::string::npos);
    EXPECT_TRUE(output.find("# TYPE active_connections gauge") != std::string::npos);
    EXPECT_TRUE(output.find("active_connections 7.00") != std::string::npos);
    
    EXPECT_TRUE(output.find("# HELP request_duration Request duration") != std::string::npos);
    EXPECT_TRUE(output.find("# TYPE request_duration histogram") != std::string::npos);
    EXPECT_TRUE(output.find("request_duration_sum 123.45") != std::string::npos);
    EXPECT_TRUE(output.find("request_duration_count 1") != std::string::npos);
}

TEST_F(MetricsServiceTest, RecordsHttpRequestMetrics) {
    // 记录一些HTTP请求
    metricsService_->recordHttpRequest("GET", "/api/test", 200, 15.5);
    metricsService_->recordHttpRequest("POST", "/api/login", 401, 8.2);
    metricsService_->recordHttpRequest("GET", "/metrics", 200, 2.1);
    
    std::string output = metricsService_->getPrometheusMetrics();
    
    // 验证请求总数
    EXPECT_TRUE(output.find("http_requests_total 3") != std::string::npos);
    
    // 验证耗时直方图有数据
    EXPECT_TRUE(output.find("http_request_duration_ms_count 3") != std::string::npos);
    EXPECT_TRUE(output.find("http_request_duration_ms_sum 25.80") != std::string::npos);
}

TEST_F(MetricsServiceTest, RecordsConnectionMetrics) {
    // 记录连接事件
    metricsService_->recordConnection();
    metricsService_->recordConnection();
    metricsService_->recordConnection();
    metricsService_->recordDisconnection();
    
    std::string output = metricsService_->getPrometheusMetrics();
    
    // 应该有2个活跃连接 (3个连接 - 1个断开)
    EXPECT_TRUE(output.find("http_connections_active 2.00") != std::string::npos);
}

class HttpMetricsMiddlewareTest : public ::testing::Test {
protected:
    void SetUp() override {
        metricsService_ = std::make_shared<MetricsService>();
        middleware_ = std::make_shared<HttpMetricsMiddleware>(metricsService_);
    }

    std::shared_ptr<MetricsService> metricsService_;
    std::shared_ptr<HttpMetricsMiddleware> middleware_;
};

TEST_F(HttpMetricsMiddlewareTest, CanWrapHandlerAndRecordMetrics) {
    bool handlerCalled = false;
    
    // 创建一个简单的处理函数
    auto handler = [&handlerCalled](const HttpRequest& req, HttpResponse* resp) {
        handlerCalled = true;
        resp->setStatusCode(HttpResponse::k200Ok);
        // 模拟一些处理时间
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    };
    
    // 包装处理函数
    auto wrappedHandler = middleware_->wrapHandler(handler);
    
    // 创建测试请求和响应
    HttpRequest request;
    // 注意：这里我们不直接设置method和path，因为它们是通过解析设置的
    // 在实际使用中，这些值是通过HTTP解析器设置的
    
    HttpResponse response(false); // false表示不关闭连接
    
    // 调用包装后的处理函数
    wrappedHandler(request, &response);
    
    // 验证原始处理函数被调用
    EXPECT_TRUE(handlerCalled);
    
    // 验证指标被记录（即使request的path为空，也应该记录指标）
    std::string metricsOutput = metricsService_->getPrometheusMetrics();
    EXPECT_TRUE(metricsOutput.find("http_requests_total 1") != std::string::npos);
    EXPECT_TRUE(metricsOutput.find("http_request_duration_ms_count 1") != std::string::npos);
}

TEST_F(HttpMetricsMiddlewareTest, HandlesMetricsRequest) {
    // 先注册一些指标，确保有数据输出
    auto counter = metricsService_->registerCounter("test_counter", "A test counter");
    counter->increment(42);
    
    HttpRequest request;
    HttpResponse response(false);
    
    // 处理指标请求
    middleware_->handleMetricsRequest(request, &response);
    
    // 验证响应状态码
    EXPECT_EQ(response.statusCode(), HttpResponse::k200Ok);
    
    // 响应体应该包含指标数据
    std::string body = response.body();
    EXPECT_TRUE(body.find("# HELP") != std::string::npos);
    EXPECT_TRUE(body.find("# TYPE") != std::string::npos);
    EXPECT_TRUE(body.find("test_counter 42") != std::string::npos);
}
