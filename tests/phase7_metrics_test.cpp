#include <gtest/gtest.h>
#include "base/MetricsService.h"
#include <iostream>
#include <thread>
#include <chrono>

using namespace base;

class Phase7MetricsTest : public ::testing::Test {
protected:
    void SetUp() override {
        metricsService = std::make_unique<MetricsService>();
    }

    void TearDown() override {
        metricsService.reset();
    }

    std::unique_ptr<MetricsService> metricsService;
};

TEST_F(Phase7MetricsTest, BasicJSONOutput) {
    // 测试基本的JSON输出
    auto json = metricsService->getMetricsAsJson();
    
    EXPECT_TRUE(json.contains("timestamp"));
    EXPECT_TRUE(json.contains("server_info"));
    EXPECT_TRUE(json.contains("http_metrics"));
    EXPECT_TRUE(json.contains("system_metrics"));
    EXPECT_TRUE(json.contains("websocket_metrics"));
    
    // 检查服务器信息
    EXPECT_EQ(json["server_info"]["name"], "my_server");
    EXPECT_EQ(json["server_info"]["version"], "3.0.0");
    EXPECT_EQ(json["server_info"]["build"], "Phase7-RealTimeMonitoring");
    
    std::cout << "Basic JSON Output:\n" << json.dump(2) << std::endl;
}

TEST_F(Phase7MetricsTest, HTTPRequestTracking) {
    // 模拟一些HTTP请求
    metricsService->recordHttpRequest("GET", "/api/users", 200, 1.23);
    metricsService->recordHttpRequest("POST", "/api/users", 201, 2.45);
    metricsService->recordHttpRequest("GET", "/api/users", 404, 0.89);
    metricsService->recordHttpRequest("GET", "/api/orders", 200, 0.67);
    metricsService->recordHttpRequest("POST", "/api/orders", 500, 3.21);
    
    auto json = metricsService->getMetricsAsJson();
    
    // 检查HTTP指标
    EXPECT_EQ(json["http_metrics"]["total_requests"], 5);
    EXPECT_GT(json["http_metrics"]["average_response_time_ms"], 0);
    
    // 检查状态码统计
    EXPECT_EQ(json["http_metrics"]["status_codes"]["2xx_success"], 3);
    EXPECT_EQ(json["http_metrics"]["status_codes"]["4xx_client_error"], 1);
    EXPECT_EQ(json["http_metrics"]["status_codes"]["5xx_server_error"], 1);
    
    // 检查端点统计
    auto endpoints = json["http_metrics"]["endpoints"];
    EXPECT_TRUE(endpoints.is_array());
    EXPECT_GE(endpoints.size(), 2); // 至少有两个端点
    
    std::cout << "HTTP Request Tracking JSON:\n" << json.dump(2) << std::endl;
}

TEST_F(Phase7MetricsTest, QPSCalculation) {
    // 模拟一系列请求来测试QPS计算
    for (int i = 0; i < 10; ++i) {
        metricsService->recordHttpRequest("GET", "/test", 200, 0.1);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    
    auto json = metricsService->getMetricsAsJson();
    
    // QPS应该大于0（因为我们在过去60秒内有请求）
    EXPECT_GT(json["http_metrics"]["requests_per_second"], 0);
    
    std::cout << "QPS Calculation JSON:\n" << json.dump(2) << std::endl;
}

TEST_F(Phase7MetricsTest, ConnectionTracking) {
    // 测试连接追踪
    metricsService->recordConnection();
    metricsService->recordConnection();
    metricsService->recordConnection();
    
    auto json = metricsService->getMetricsAsJson();
    EXPECT_EQ(json["http_metrics"]["active_connections"], 3);
    
    metricsService->recordDisconnection();
    json = metricsService->getMetricsAsJson();
    EXPECT_EQ(json["http_metrics"]["active_connections"], 2);
    
    std::cout << "Connection Tracking JSON:\n" << json.dump(2) << std::endl;
}

TEST_F(Phase7MetricsTest, EndpointMetricsDetail) {
    // 测试详细的端点指标
    metricsService->recordHttpRequest("GET", "/api/users", 200, 1.0);
    metricsService->recordHttpRequest("GET", "/api/users", 200, 2.0);
    metricsService->recordHttpRequest("GET", "/api/users", 404, 0.5);
    metricsService->recordHttpRequest("POST", "/api/users", 201, 3.0);
    
    auto endpointMetrics = metricsService->getEndpointMetrics();
    
    EXPECT_TRUE(endpointMetrics.is_array());
    EXPECT_GE(endpointMetrics.size(), 2);
    
    // 查找GET /api/users端点
    bool foundGetUsers = false;
    for (const auto& endpoint : endpointMetrics) {
        if (endpoint["path"] == "GET /api/users") {
            foundGetUsers = true;
            EXPECT_EQ(endpoint["request_count"], 3);
            EXPECT_GT(endpoint["avg_duration_ms"], 0);
            EXPECT_GT(endpoint["total_duration_ms"], 0);
            
            // 检查状态码统计
            auto statusCodes = endpoint["status_codes"];
            EXPECT_EQ(statusCodes["200"], 2);
            EXPECT_EQ(statusCodes["404"], 1);
        }
    }
    
    EXPECT_TRUE(foundGetUsers);
    
    std::cout << "Endpoint Metrics Detail:\n" << endpointMetrics.dump(2) << std::endl;
}

TEST_F(Phase7MetricsTest, SystemMetrics) {
    auto json = metricsService->getMetricsAsJson();
    
    // 检查系统指标是否存在
    EXPECT_TRUE(json["system_metrics"].contains("memory_usage_mb"));
    EXPECT_TRUE(json["system_metrics"].contains("cpu_usage_percent"));
    
    // 系统指标应该是数值类型
    EXPECT_TRUE(json["system_metrics"]["memory_usage_mb"].is_number());
    EXPECT_TRUE(json["system_metrics"]["cpu_usage_percent"].is_number());
    
    std::cout << "System Metrics JSON:\n" << json["system_metrics"].dump(2) << std::endl;
}

TEST_F(Phase7MetricsTest, UptimeTracking) {
    auto json = metricsService->getMetricsAsJson();
    
    // 检查运行时间
    EXPECT_GE(json["server_info"]["uptime_seconds"], 0);
    
    // 等待一秒后再次检查
    std::this_thread::sleep_for(std::chrono::seconds(1));
    
    auto json2 = metricsService->getMetricsAsJson();
    EXPECT_GT(json2["server_info"]["uptime_seconds"], json["server_info"]["uptime_seconds"]);
    
    std::cout << "Uptime Tracking - Initial: " << json["server_info"]["uptime_seconds"] 
              << "s, After 1s: " << json2["server_info"]["uptime_seconds"] << "s" << std::endl;
}

// 性能测试：验证JSON生成的性能
TEST_F(Phase7MetricsTest, JSONGenerationPerformance) {
    // 先添加一些数据
    for (int i = 0; i < 1000; ++i) {
        metricsService->recordHttpRequest("GET", "/test" + std::to_string(i % 10), 200, 1.0);
    }
    
    auto start = std::chrono::high_resolution_clock::now();
    
    // 生成JSON 100次
    for (int i = 0; i < 100; ++i) {
        auto json = metricsService->getMetricsAsJson();
        // 确保JSON不为空
        EXPECT_FALSE(json.empty());
    }
    
    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    
    std::cout << "JSON Generation Performance: 100 calls took " 
              << duration.count() << " microseconds" << std::endl;
    std::cout << "Average per call: " << duration.count() / 100.0 << " microseconds" << std::endl;
    
    // JSON生成应该很快（每次调用不超过1ms）
    EXPECT_LT(duration.count() / 100.0, 1000); // 平均每次少于1ms
}
