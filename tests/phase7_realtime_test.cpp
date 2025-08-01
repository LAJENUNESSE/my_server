#include <gtest/gtest.h>
#include "base/MetricsService.h"
#include "base/MetricsPublisher.h"
#include "net/WebSocketMetricsHandler.h"
#include "base/CacheService.h"
#include "base/ServiceContainer.h"
#include "net/WebSocketManager.h"
#include <iostream>
#include <thread>
#include <chrono>
#include <atomic>

using namespace base;
using namespace net;

class Phase7RealtimeTest : public ::testing::Test {
protected:
    void SetUp() override {
        // 初始化ServiceContainer
        serviceContainer = std::make_shared<ServiceContainer>();
        
        // 创建服务实例
        metricsService = std::make_shared<MetricsService>();
        cacheService = std::make_shared<MemoryCacheService>(); // 使用内存缓存进行测试
        wsManager = std::make_shared<WebSocketManager>();
        
        // 注册服务到容器
        serviceContainer->registerService<MetricsService>(metricsService);
        serviceContainer->registerService<ICacheService>(cacheService);
        serviceContainer->registerService<WebSocketManager>(wsManager);
        
        // 创建发布者和处理器
        metricsPublisher = std::make_unique<MetricsPublisher>(serviceContainer);
        wsMetricsHandler = std::make_unique<WebSocketMetricsHandler>(serviceContainer);
    }

    void TearDown() override {
        metricsPublisher.reset();
        wsMetricsHandler.reset();
        serviceContainer.reset();
    }

    std::shared_ptr<ServiceContainer> serviceContainer;
    std::shared_ptr<MetricsService> metricsService;
    std::shared_ptr<ICacheService> cacheService;
    std::shared_ptr<WebSocketManager> wsManager;
    std::unique_ptr<MetricsPublisher> metricsPublisher;
    std::unique_ptr<WebSocketMetricsHandler> wsMetricsHandler;
};

TEST_F(Phase7RealtimeTest, MetricsServiceBasicFunctionality) {
    // 测试MetricsService基本功能
    EXPECT_TRUE(metricsService != nullptr);
    
    // 添加一些测试数据
    metricsService->recordHttpRequest("GET", "/api/test", 200, 1.5);
    metricsService->recordHttpRequest("POST", "/api/test", 201, 2.3);
    metricsService->recordConnection();
    
    auto json = metricsService->getMetricsAsJson();
    
    EXPECT_EQ(json["http_metrics"]["total_requests"], 2);
    EXPECT_EQ(json["http_metrics"]["active_connections"], 1);
    EXPECT_GT(json["http_metrics"]["average_response_time_ms"], 0);
    
    std::cout << "基础MetricsService测试通过 ✅" << std::endl;
    std::cout << "JSON输出:\n" << json.dump(2) << std::endl;
}

TEST_F(Phase7RealtimeTest, CacheServicePublishSubscribe) {
    // 测试缓存服务的发布/订阅功能
    std::string testChannel = "test_metrics";
    std::string testMessage = R"({
        "timestamp": 1234567890,
        "test_data": "Hello from Redis"
    })";
    
    std::atomic<bool> messageReceived{false};
    std::string receivedMessage;
    
    // 创建订阅线程
    std::thread subscriber([&]() {
        auto messages = cacheService->subscribe(testChannel, 1000); // 1秒超时
        if (!messages.empty()) {
            receivedMessage = messages[0];
            messageReceived = true;
        }
    });
    
    // 等待订阅者准备就绪
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    
    // 发布消息
    bool published = cacheService->publish(testChannel, testMessage);
    EXPECT_TRUE(published);
    
    // 等待消息接收
    subscriber.join();
    
    // 验证消息接收
    EXPECT_TRUE(messageReceived);
    EXPECT_EQ(receivedMessage, testMessage);
    
    std::cout << "缓存服务发布/订阅测试通过 ✅" << std::endl;
    std::cout << "发布的消息: " << testMessage << std::endl;
    std::cout << "接收的消息: " << receivedMessage << std::endl;
}

TEST_F(Phase7RealtimeTest, MetricsPublisherFunctionality) {
    // 测试MetricsPublisher的发布功能
    
    // 添加一些测试指标
    metricsService->recordHttpRequest("GET", "/api/metrics", 200, 1.0);
    metricsService->recordHttpRequest("POST", "/api/metrics", 201, 2.0);
    metricsService->recordConnection();
    metricsService->recordConnection();
    
    // 执行一次发布
    bool publishResult = metricsPublisher->executePublish();
    EXPECT_TRUE(publishResult);
    
    // 检查发布统计
    auto stats = metricsPublisher->getPublishStats();
    EXPECT_GT(stats["total_publishes"], 0);
    EXPECT_EQ(stats["failed_publishes"], 0);
    
    std::cout << "MetricsPublisher发布测试通过 ✅" << std::endl;
    std::cout << "发布统计: " << stats.dump(2) << std::endl;
}

TEST_F(Phase7RealtimeTest, WebSocketManagerBroadcast) {
    // 测试WebSocketManager的广播功能
    std::string testMessage = R"({
        "type": "metrics_update",
        "data": {
            "qps": 15.5,
            "active_connections": 42
        }
    })";
    
    // 由于我们没有真实的WebSocket连接，这里主要测试方法不崩溃
    // 在真实环境中，这将向所有连接的客户端广播消息
    wsManager->broadcastMessage(testMessage);
    
    std::cout << "WebSocketManager广播测试通过 ✅" << std::endl;
    std::cout << "广播消息: " << testMessage << std::endl;
}

TEST_F(Phase7RealtimeTest, WebSocketMetricsHandlerPoll) {
    // 测试WebSocketMetricsHandler的轮询功能
    
    // 首先通过MetricsPublisher发布一些数据
    metricsService->recordHttpRequest("GET", "/api/poll", 200, 0.8);
    metricsService->recordHttpRequest("POST", "/api/poll", 201, 1.2);
    
    bool publishResult = metricsPublisher->executePublish();
    EXPECT_TRUE(publishResult);
    
    // 执行一次轮询
    bool pollResult = wsMetricsHandler->pollMetrics();
    EXPECT_TRUE(pollResult);
    
    std::cout << "WebSocketMetricsHandler轮询测试通过 ✅" << std::endl;
}

TEST_F(Phase7RealtimeTest, CompleteDataPipeline) {
    // 测试完整的数据管道：MetricsService → Publisher → Subscriber → WebSocket
    
    std::cout << "\n=== 开始完整数据管道测试 ===" << std::endl;
    
    // 1. 添加测试指标
    std::cout << "1. 添加测试指标..." << std::endl;
    for (int i = 0; i < 5; ++i) {
        metricsService->recordHttpRequest("GET", "/api/pipeline", 200, 1.0 + i * 0.5);
    }
    metricsService->recordConnection();
    metricsService->recordConnection();
    
    auto initialJson = metricsService->getMetricsAsJson();
    std::cout << "   初始指标: " << initialJson["http_metrics"]["total_requests"] << " 请求" << std::endl;
    
    // 2. 通过Publisher发布指标
    std::cout << "2. 发布指标到缓存..." << std::endl;
    bool publishResult = metricsPublisher->executePublish();
    EXPECT_TRUE(publishResult);
    std::cout << "   发布结果: " << (publishResult ? "成功" : "失败") << std::endl;
    
    // 3. 通过WebSocketHandler轮询并广播
    std::cout << "3. 轮询并广播到WebSocket..." << std::endl;
    bool pollResult = wsMetricsHandler->pollMetrics();
    EXPECT_TRUE(pollResult);
    std::cout << "   轮询结果: " << (pollResult ? "成功" : "失败") << std::endl;
    
    // 4. 检查发布统计
    std::cout << "4. 检查发布统计..." << std::endl;
    auto publishStats = metricsPublisher->getPublishStats();
    EXPECT_GT(publishStats["total_publishes"], 0);
    std::cout << "   总发布次数: " << publishStats["total_publishes"] << std::endl;
    std::cout << "   失败次数: " << publishStats["failed_publishes"] << std::endl;
    
    std::cout << "\n✅ 完整数据管道测试通过！" << std::endl;
}

TEST_F(Phase7RealtimeTest, HighFrequencyUpdates) {
    // 测试高频更新性能
    std::cout << "\n=== 高频更新性能测试 ===" << std::endl;
    
    auto start = std::chrono::high_resolution_clock::now();
    
    // 模拟100次快速更新
    for (int i = 0; i < 100; ++i) {
        metricsService->recordHttpRequest("GET", "/api/perf", 200, 1.0);
        
        if (i % 10 == 0) {  // 每10次请求发布一次
            metricsPublisher->executePublish();
            wsMetricsHandler->pollMetrics();
        }
    }
    
    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    
    std::cout << "100次更新 + 10次发布/轮询耗时: " << duration.count() << " 微秒" << std::endl;
    std::cout << "平均每次更新: " << duration.count() / 100.0 << " 微秒" << std::endl;
    
    // 性能应该很好（每次更新少于100微秒）
    EXPECT_LT(duration.count() / 100.0, 100);
    
    auto finalJson = metricsService->getMetricsAsJson();
    EXPECT_EQ(finalJson["http_metrics"]["total_requests"], 100);
    
    std::cout << "✅ 高频更新性能测试通过！" << std::endl;
}

TEST_F(Phase7RealtimeTest, ErrorHandlingAndRecovery) {
    // 测试错误处理和恢复
    std::cout << "\n=== 错误处理和恢复测试 ===" << std::endl;
    
    // 1. 测试空数据发布
    auto emptyStats = metricsPublisher->getPublishStats();
    std::cout << "空数据发布统计: " << emptyStats.dump() << std::endl;
    
    // 2. 测试无效通道订阅
    auto invalidMessages = cacheService->subscribe("invalid_channel", 100);
    EXPECT_TRUE(invalidMessages.empty());
    std::cout << "无效通道订阅返回空消息 ✅" << std::endl;
    
    // 3. 测试大量数据处理
    for (int i = 0; i < 1000; ++i) {
        metricsService->recordHttpRequest("GET", "/stress", 200, 0.1);
    }
    
    bool stressPublish = metricsPublisher->executePublish();
    EXPECT_TRUE(stressPublish);
    
    bool stressPoll = wsMetricsHandler->pollMetrics();
    EXPECT_TRUE(stressPoll);
    
    std::cout << "大量数据处理测试通过 ✅" << std::endl;
}
