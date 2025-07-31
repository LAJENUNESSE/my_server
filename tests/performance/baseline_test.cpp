#include "PerformanceBenchmark.h"
#include <spdlog/spdlog.h>
#include <nlohmann/json.hpp>
#include <iostream>
#include <fstream>
#include <thread>
#include <chrono>

/**
 * @brief 基准性能测试主程序
 * 
 * 测试当前服务器的基准性能，为后续优化提供对比数据
 */
int main(int argc, char* argv[]) {
    spdlog::set_level(spdlog::level::info);
    spdlog::info("=== 性能基准测试开始 ===");
    
    // 解析命令行参数
    std::string serverUrl = "http://localhost:9999";
    size_t concurrency = 50;
    size_t totalRequests = 10000;
    
    if (argc > 1) serverUrl = argv[1];
    if (argc > 2) concurrency = std::atoi(argv[2]);
    if (argc > 3) totalRequests = std::atoi(argv[3]);
    
    spdlog::info("测试配置:");
    spdlog::info("  服务器地址: {}", serverUrl);
    spdlog::info("  并发数: {}", concurrency);
    spdlog::info("  总请求数: {}", totalRequests);
    
    // 创建性能测试实例
    PerformanceBenchmark benchmark("基准性能测试");
    benchmark.setTestParameters(concurrency, totalRequests, serverUrl);
    
    std::vector<PerformanceResult> results;
    
    // 等待服务器启动
    spdlog::info("等待服务器启动...");
    std::this_thread::sleep_for(std::chrono::seconds(2));
    
    try {
        // 1. HTTP GET 根路径测试
        spdlog::info("\n--- 测试1: HTTP GET 根路径 ---");
        auto result1 = benchmark.runHttpGetTest("/");
        results.push_back(result1);
        
        std::this_thread::sleep_for(std::chrono::seconds(1));
        
        // 2. HTTP GET API测试
        spdlog::info("\n--- 测试2: HTTP GET Hello接口 ---");
        auto result2 = benchmark.runHttpGetTest("/hello");
        results.push_back(result2);
        
        std::this_thread::sleep_for(std::chrono::seconds(1));
        
        // 3. HTTP POST 测试
        spdlog::info("\n--- 测试3: HTTP POST Hello测试 ---");
        nlohmann::json testData;
        testData["message"] = "performance test";
        testData["timestamp"] = std::chrono::system_clock::now().time_since_epoch().count();
        
        auto result3 = benchmark.runHttpPostTest("/hello", testData.dump());
        results.push_back(result3);
        
        std::this_thread::sleep_for(std::chrono::seconds(1));
        
        // 4. 健康检查测试
        spdlog::info("\n--- 测试4: 健康检查接口 ---");
        auto result4 = benchmark.runHttpGetTest("/health");
        results.push_back(result4);
        
        std::this_thread::sleep_for(std::chrono::seconds(1));
        
        // 5. 长连接Keep-Alive测试（模拟）
        spdlog::info("\n--- 测试5: 长连接保持测试 ---");
        benchmark.setTestParameters(concurrency / 2, totalRequests / 2, serverUrl);
        auto result5 = benchmark.runHttpGetTest("/hello");
        result5.testName = "基准性能测试 - 长连接保持";
        results.push_back(result5);
        
    } catch (const std::exception& e) {
        spdlog::error("测试过程中发生错误: {}", e.what());
        return 1;
    }
    
    // 生成报告
    spdlog::info("\n=== 生成测试报告 ===");
    
    // 保存JSON格式结果
    auto timestamp = std::chrono::system_clock::now().time_since_epoch().count();
    std::string jsonFilename = "baseline_performance_" + std::to_string(timestamp) + ".json";
    benchmark.saveResultsToFile(results, jsonFilename);
    
    // 生成Markdown报告
    std::string report = benchmark.generateReport(results);
    std::string reportFilename = "baseline_performance_" + std::to_string(timestamp) + ".md";
    
    std::ofstream reportFile(reportFilename);
    reportFile << report;
    reportFile.close();
    
    spdlog::info("Markdown报告已保存到: {}", reportFilename);
    
    // 输出摘要
    spdlog::info("\n=== 基准测试摘要 ===");
    for (const auto& result : results) {
        spdlog::info("{}: QPS={:.2f}, 平均响应时间={:.2f}ms, 成功率={:.1f}%",
                     result.testName, result.qps, result.avgResponseTimeMs, result.successRate);
    }
    
    // 计算总体性能指标
    double totalQps = 0;
    double avgResponseTime = 0;
    double avgSuccessRate = 0;
    
    for (const auto& result : results) {
        totalQps += result.qps;
        avgResponseTime += result.avgResponseTimeMs;
        avgSuccessRate += result.successRate;
    }
    
    avgResponseTime /= results.size();
    avgSuccessRate /= results.size();
    
    spdlog::info("\n=== 基准性能指标 ===");
    spdlog::info("总体QPS: {:.2f}", totalQps);
    spdlog::info("平均响应时间: {:.2f}ms", avgResponseTime);
    spdlog::info("平均成功率: {:.1f}%", avgSuccessRate);
    
    spdlog::info("\n=== 基准测试完成 ===");
    
    return 0;
}
