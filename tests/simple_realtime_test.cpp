#include <gtest/gtest.h>
#include "base/MetricsService.h"
#include "base/CacheService.h"
#include <iostream>
#include <thread>
#include <chrono>
#include <atomic>
#include <string>
#include <vector>
#include <curl/curl.h>
#include <spdlog/spdlog.h>


using namespace base;

// Callback function to receive response data from libcurl
size_t WriteCallback(void* contents, size_t size, size_t nmemb, std::string* userp) {
    userp->append((char*)contents, size * nmemb);
    return size * nmemb;
}

// HTTP GET test function, adapted for GTest
bool httpGetRequest(const std::string& url) {
    CURL* curl;
    CURLcode res;
    std::string response;

    // It's good practice to initialize curl for each thread/call if used in parallel
    curl = curl_easy_init();
    if (curl) {
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 5L); // 5-second timeout

        res = curl_easy_perform(curl);

        long response_code;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response_code);

        curl_easy_cleanup(curl);

        if (res == CURLE_OK && response_code == 200) {
            spdlog::info("HTTP GET SUCCESS: {} (Code: {})", url, response_code);
            return true;
        } else {
            spdlog::error("HTTP GET FAILED: {} (Code: {}, CurlError: {})", url, response_code, curl_easy_strerror(res));
            return false;
        }
    }
    return false;
}


class SimpleRealtimeTest : public ::testing::Test {
protected:
    void SetUp() override {
        // 创建服务实例
        metricsService = std::make_shared<MetricsService>();
        cacheService = std::make_shared<MemoryCacheService>(); // 使用内存缓存进行测试
    }

    void TearDown() override {
        metricsService.reset();
        cacheService.reset();
    }

    std::shared_ptr<MetricsService> metricsService;
    std::shared_ptr<ICacheService> cacheService;
};

TEST_F(SimpleRealtimeTest, MetricsServiceJSONOutput) {
    // 测试MetricsService的JSON输出
    std::cout << "\n=== 测试MetricsService JSON输出 ===" << std::endl;
    
    // 添加一些测试数据
    metricsService->recordHttpRequest("GET", "/api/test", 200, 1.5);
    metricsService->recordHttpRequest("POST", "/api/test", 201, 2.3);
    metricsService->recordHttpRequest("GET", "/api/users", 404, 0.8);
    metricsService->recordConnection();
    metricsService->recordConnection();
    
    auto json = metricsService->getMetricsAsJson();
    
    // 验证JSON结构
    EXPECT_TRUE(json.contains("timestamp"));
    EXPECT_TRUE(json.contains("server_info"));
    EXPECT_TRUE(json.contains("http_metrics"));
    EXPECT_TRUE(json.contains("system_metrics"));
    
    // 验证HTTP指标
    EXPECT_EQ(json["http_metrics"]["total_requests"], 3);
    EXPECT_EQ(json["http_metrics"]["active_connections"], 2);
    EXPECT_GT(json["http_metrics"]["average_response_time_ms"], 0);
    
    // 验证状态码统计
    EXPECT_EQ(json["http_metrics"]["status_codes"]["2xx_success"], 2);
    EXPECT_EQ(json["http_metrics"]["status_codes"]["4xx_client_error"], 1);
    
    std::cout << "✅ MetricsService JSON输出测试通过" << std::endl;
    std::cout << "JSON输出:\n" << json.dump(2) << std::endl;
}

TEST_F(SimpleRealtimeTest, CacheServiceBasicOperations) {
    // 测试缓存服务的基本操作
    std::cout << "\n=== 测试缓存服务基本操作 ===" << std::endl;
    
    // 测试set/get操作
    bool setResult = cacheService->set("test_key", "test_value");
    EXPECT_TRUE(setResult);
    
    auto getValue = cacheService->get("test_key");
    EXPECT_TRUE(getValue.has_value());
    EXPECT_EQ(getValue.value(), "test_value");
    
    // 测试exists操作
    bool exists = cacheService->exists("test_key");
    EXPECT_TRUE(exists);
    
    // 测试del操作
    bool delResult = cacheService->del("test_key");
    EXPECT_TRUE(delResult);
    
    // 验证删除后不存在
    exists = cacheService->exists("test_key");
    EXPECT_FALSE(exists);
    
    std::cout << "✅ 缓存服务基本操作测试通过" << std::endl;
}

TEST_F(SimpleRealtimeTest, CacheServicePublishFunction) {
    // 测试缓存服务的发布功能
    std::cout << "\n=== 测试缓存服务发布功能 ===" << std::endl;
    
    std::string testChannel = "metrics_channel";
    
    // 准备测试数据
    metricsService->recordHttpRequest("GET", "/api/metrics", 200, 1.2);
    auto metricsJson = metricsService->getMetricsAsJson();
    std::string metricsData = metricsJson.dump();
    
    // 测试发布功能
    long publishResult = cacheService->publish(testChannel, metricsData);
    
    // 对于MemoryCacheService，publish应该返回-1（不支持发布/订阅）
    // 但不应该崩溃或抛出异常
    EXPECT_EQ(publishResult, -1); // MemoryCacheService不支持pub/sub
    
    std::cout << "✅ 缓存服务发布功能测试通过" << std::endl;
    std::cout << "发布结果: " << publishResult << " 个订阅者" << std::endl;
    std::cout << "发布的数据大小: " << metricsData.size() << " 字节" << std::endl;
}

TEST_F(SimpleRealtimeTest, MetricsServiceRealTimeUpdates) {
    // 测试实时指标更新
    std::cout << "\n=== 测试实时指标更新 ===" << std::endl;
    
    auto initialJson = metricsService->getMetricsAsJson();
    auto initialRequests = initialJson["http_metrics"]["total_requests"];
    
    // 模拟一系列请求
    for (int i = 0; i < 10; ++i) {
        metricsService->recordHttpRequest("GET", "/api/realtime", 200, 0.5 + i * 0.1);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    
    auto updatedJson = metricsService->getMetricsAsJson();
    auto updatedRequests = updatedJson["http_metrics"]["total_requests"];
    
    // 验证请求数增加了10（需要转换为数值类型）
    int initialCount = initialRequests.is_number() ? initialRequests.get<int>() : 0;
    int updatedCount = updatedRequests.is_number() ? updatedRequests.get<int>() : 0;
    EXPECT_EQ(updatedCount - initialCount, 10);
    
    // 验证QPS计算
    auto qps = updatedJson["http_metrics"]["requests_per_second"];
    EXPECT_GT(qps, 0);
    
    std::cout << "✅ 实时指标更新测试通过" << std::endl;
    std::cout << "初始请求数: " << initialRequests << std::endl;
    std::cout << "更新后请求数: " << updatedRequests << std::endl;
    std::cout << "当前QPS: " << qps << std::endl;
}

TEST_F(SimpleRealtimeTest, EndpointStatistics) {
    // 测试端点统计功能
    std::cout << "\n=== 测试端点统计功能 ===" << std::endl;
    
    // 模拟不同端点的请求
    metricsService->recordHttpRequest("GET", "/api/users", 200, 1.0);
    metricsService->recordHttpRequest("GET", "/api/users", 200, 1.5);
    metricsService->recordHttpRequest("GET", "/api/users", 404, 0.5);
    metricsService->recordHttpRequest("POST", "/api/users", 201, 2.0);
    metricsService->recordHttpRequest("GET", "/api/orders", 200, 1.2);
    
    auto endpointMetrics = metricsService->getEndpointMetrics();
    
    EXPECT_TRUE(endpointMetrics.is_array());
    EXPECT_GE(endpointMetrics.size(), 2); // 至少有两个端点
    
    // 检查GET /api/users端点统计
    bool foundGetUsers = false;
    for (const auto& endpoint : endpointMetrics) {
        if (endpoint["path"] == "GET /api/users") {
            foundGetUsers = true;
            EXPECT_EQ(endpoint["request_count"], 3);
            EXPECT_GT(endpoint["avg_duration_ms"], 0);
            
            // 检查状态码统计
            auto statusCodes = endpoint["status_codes"];
            EXPECT_EQ(statusCodes["200"], 2);
            EXPECT_EQ(statusCodes["404"], 1);
        }
    }
    
    EXPECT_TRUE(foundGetUsers);
    
    std::cout << "✅ 端点统计功能测试通过" << std::endl;
    std::cout << "端点统计详情:\n" << endpointMetrics.dump(2) << std::endl;
}

TEST_F(SimpleRealtimeTest, PerformanceBenchmark) {
    // 性能基准测试
    std::cout << "\n=== 性能基准测试 ===" << std::endl;
    
    auto start = std::chrono::high_resolution_clock::now();
    
    // 执行1000次操作
    for (int i = 0; i < 1000; ++i) {
        metricsService->recordHttpRequest("GET", "/perf", 200, 1.0);
        
        if (i % 100 == 0) {
            // 每100次请求生成一次JSON
            auto json = metricsService->getMetricsAsJson();
            EXPECT_FALSE(json.empty());
        }
    }
    
    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    
    std::cout << "1000次操作 + 10次JSON生成耗时: " << duration.count() << " 微秒" << std::endl;
    std::cout << "平均每次操作: " << duration.count() / 1000.0 << " 微秒" << std::endl;
    
    // 性能应该很好（每次操作少于10微秒）
    EXPECT_LT(duration.count() / 1000.0, 10);
    
    auto finalJson = metricsService->getMetricsAsJson();
    EXPECT_EQ(finalJson["http_metrics"]["total_requests"], 1000);
    
    std::cout << "✅ 性能基准测试通过" << std::endl;
}

TEST_F(SimpleRealtimeTest, SystemMetricsCollection) {
    // 测试系统指标收集
    std::cout << "\n=== 测试系统指标收集 ===" << std::endl;
    
    auto json = metricsService->getMetricsAsJson();
    
    // 检查系统指标
    EXPECT_TRUE(json["system_metrics"].contains("memory_usage_mb"));
    EXPECT_TRUE(json["system_metrics"].contains("cpu_usage_percent"));
    
    auto memoryUsage = json["system_metrics"]["memory_usage_mb"];
    auto cpuUsage = json["system_metrics"]["cpu_usage_percent"];
    
    // 验证系统指标的合理性
    EXPECT_TRUE(memoryUsage.is_number());
    EXPECT_TRUE(cpuUsage.is_number());
    EXPECT_GE(memoryUsage, 0);
    EXPECT_GE(cpuUsage, 0);
    EXPECT_LE(cpuUsage, 100);
    
    std::cout << "✅ 系统指标收集测试通过" << std::endl;
    std::cout << "内存使用: " << memoryUsage << " MB" << std::endl;
    std::cout << "CPU使用: " << cpuUsage << "%" << std::endl;
}

TEST_F(SimpleRealtimeTest, CompleteDataPipelineSimulation) {
    // 模拟完整的数据管道流程
    std::cout << "\n=== 完整数据管道模拟测试 ===" << std::endl;
    
    // 1. 模拟Web请求
    std::cout << "1. 模拟Web请求..." << std::endl;
    for (int i = 0; i < 5; ++i) {
        metricsService->recordHttpRequest("GET", "/api/dashboard", 200, 1.0 + i * 0.2);
        metricsService->recordConnection();
    }
    
    // 2. 生成实时监控数据
    std::cout << "2. 生成实时监控数据..." << std::endl;
    auto dashboardData = metricsService->getMetricsAsJson();
    std::string jsonString = dashboardData.dump();
    
    // 3. 模拟发布到缓存
    std::cout << "3. 模拟发布到缓存..." << std::endl;
    long publishResult = cacheService->publish("dashboard_metrics", jsonString);
    EXPECT_EQ(publishResult, -1); // MemoryCacheService不支持pub/sub
    
    // 4. 验证数据完整性
    std::cout << "4. 验证数据完整性..." << std::endl;
    EXPECT_EQ(dashboardData["http_metrics"]["total_requests"], 5);
    EXPECT_EQ(dashboardData["http_metrics"]["active_connections"], 5);
    EXPECT_GT(dashboardData["http_metrics"]["average_response_time_ms"], 0);
    
    // 5. 验证JSON格式
    std::cout << "5. 验证JSON格式..." << std::endl;
    EXPECT_FALSE(jsonString.empty());
    EXPECT_GT(jsonString.size(), 100); // 应该是一个相当大的JSON
    
    std::cout << "✅ 完整数据管道模拟测试通过" << std::endl;
    std::cout << "生成的JSON大小: " << jsonString.size() << " 字节" << std::endl;
    std::cout << "发布结果: " << publishResult << " 个订阅者" << std::endl;
    
    // 输出部分JSON数据供查看
    std::cout << "\n实时监控数据示例:" << std::endl;
    std::cout << dashboardData.dump(2) << std::endl;
}

// =================================================================================
// MIGRATED FROM simple_http_test.cpp
// =================================================================================
// This test requires the main server `my_server_app` to be running.
// It acts as a basic integration test.
TEST_F(SimpleRealtimeTest, HttpIntegration_BasicEndpointChecks) {
    std::cout << "\n=== HTTP集成测试: 基础端点检查 ===" << std::endl;

    // Initialize libcurl globally for the test suite
    curl_global_init(CURL_GLOBAL_DEFAULT);

    const std::string baseUrl = "http://localhost:9999";

    std::vector<std::string> endpoints = {
        "/",
        "/index.html",
        "/health", // This endpoint exists in the C++ code
        "/ready"  // This endpoint also exists
    };

    for (const auto& endpoint : endpoints) {
        std::string fullUrl = baseUrl + endpoint;
        ASSERT_TRUE(httpGetRequest(fullUrl)) << "Failed to fetch endpoint: " << endpoint;
    }

    curl_global_cleanup();
    std::cout << "✅ HTTP集成测试通过" << std::endl;
}
