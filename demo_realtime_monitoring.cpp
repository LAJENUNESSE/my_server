#include "base/MetricsService.h"
#include "base/CacheService.h"
#include "net/WebSocketManager.h"
#include <iostream>
#include <thread>
#include <chrono>
#include <signal.h>

using namespace base;
using namespace net;

// 全局变量控制程序运行
std::atomic<bool> g_running{true};

void signalHandler(int signal) {
    std::cout << "\n收到信号 " << signal << "，正在优雅关闭..." << std::endl;
    g_running = false;
}

int main() {
    // 设置信号处理
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
    
    std::cout << "🚀 Phase 7 实时监控数据传输演示程序" << std::endl;
    std::cout << "================================" << std::endl;
    
    try {
        // 1. 初始化MetricsService
        std::cout << "1. 初始化MetricsService..." << std::endl;
        auto metricsService = std::make_shared<MetricsService>();
        
        // 2. 初始化缓存服务（内存缓存用于演示）
        std::cout << "2. 初始化缓存服务..." << std::endl;
        auto cacheService = std::make_shared<MemoryCacheService>();
        
        // 3. 初始化WebSocketManager
        std::cout << "3. 初始化WebSocketManager..." << std::endl;
        auto wsManager = std::make_shared<WebSocketManager>();
        
        std::cout << "\n✅ 所有服务初始化完成" << std::endl;
        std::cout << "开始模拟实时数据流...\n" << std::endl;
        
        int requestCount = 0;
        auto startTime = std::chrono::steady_clock::now();
        
        while (g_running) {
            // 模拟Web请求
            requestCount++;
            
            // 随机生成一些请求
            std::string methods[] = {"GET", "POST", "PUT", "DELETE"};
            std::string paths[] = {"/api/users", "/api/orders", "/api/products", "/api/dashboard"};
            int statusCodes[] = {200, 201, 404, 500};
            
            std::string method = methods[requestCount % 4];
            std::string path = paths[requestCount % 4];
            int statusCode = statusCodes[requestCount % 4];
            double duration = 0.5 + (requestCount % 100) * 0.01; // 0.5-1.5ms
            
            // 记录请求
            metricsService->recordHttpRequest(method, path, statusCode, duration);
            
            // 每5个请求增加一个连接
            if (requestCount % 5 == 0) {
                metricsService->recordConnection();
            }
            
            // 每10个请求输出一次实时监控数据
            if (requestCount % 10 == 0) {
                auto currentTime = std::chrono::steady_clock::now();
                auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(currentTime - startTime).count();
                
                // 生成实时监控JSON
                auto metricsJson = metricsService->getMetricsAsJson();
                
                std::cout << \"📊 [第\" << requestCount << \"个请求] 运行时间: \" << elapsed << \"秒\" << std::endl;\n";
                std::cout << \"   QPS: \" << metricsJson[\"http_metrics\"][\"requests_per_second\"] << std::endl;\n";
                std::cout << \"   总请求数: \" << metricsJson[\"http_metrics\"][\"total_requests\"] << std::endl;\n";
                std::cout << \"   活跃连接: \" << metricsJson[\"http_metrics\"][\"active_connections\"] << std::endl;\n";
                std::cout << \"   平均响应时间: \" << metricsJson[\"http_metrics\"][\"average_response_time_ms\"] << \"ms\" << std::endl;\n";
                std::cout << \"   系统内存使用: \" << metricsJson[\"system_metrics\"][\"memory_usage_mb\"] << \"MB\" << std::endl;\n";
                
                // 模拟发布到缓存（实际环境中会发布到Redis）
                std::string jsonString = metricsJson.dump();
                long publishResult = cacheService->publish(\"dashboard_metrics\", jsonString);
                
                if (publishResult >= 0) {
                    std::cout << \"   ✅ 数据已发布到 \" << publishResult << \" 个订阅者\" << std::endl;
                } else {
                    std::cout << "   ℹ️  数据已生成（演示模式，未实际发布）" << std::endl;
                }
                
                // 模拟WebSocket广播（创建WebSocket消息格式）
                WebSocketMessage wsMessage;
                wsMessage.type = WebSocketMessageType::TEXT;
                wsMessage.payload = jsonString;
                
                wsManager->broadcastMessage(wsMessage);
                std::cout << \"   📡 数据已广播到WebSocket客户端\" << std::endl;
                
                std::cout << \"   JSON大小: \" << jsonString.size() << \" 字节\\n\" << std::endl;
            }
            
            // 控制请求频率（每100ms一个请求）
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            
            // 限制演示时间（最多1000个请求）
            if (requestCount >= 1000) {
                std::cout << \"🏁 演示完成（已处理1000个请求）\" << std::endl;
                break;
            }
        }
        
        // 最终统计
        auto finalJson = metricsService->getMetricsAsJson();
        std::cout << \"\\n📈 最终统计报告:\" << std::endl;
        std::cout << \"================================\" << std::endl;
        std::cout << \"总请求数: \" << finalJson[\"http_metrics\"][\"total_requests\"] << std::endl;
        std::cout << \"平均QPS: \" << finalJson[\"http_metrics\"][\"requests_per_second\"] << std::endl;
        std::cout << \"活跃连接数: \" << finalJson[\"http_metrics\"][\"active_connections\"] << std::endl;
        std::cout << \"平均响应时间: \" << finalJson[\"http_metrics\"][\"average_response_time_ms\"] << \"ms\" << std::endl;
        std::cout << \"成功请求: \" << finalJson[\"http_metrics\"][\"status_codes\"][\"2xx_success\"] << std::endl;
        std::cout << \"客户端错误: \" << finalJson[\"http_metrics\"][\"status_codes\"][\"4xx_client_error\"] << std::endl;
        std::cout << \"服务器错误: \" << finalJson[\"http_metrics\"][\"status_codes\"][\"5xx_server_error\"] << std::endl;
        
        std::cout << \"\\n🎯 端点统计 (Top 3):\" << std::endl;
        auto endpoints = finalJson[\"http_metrics\"][\"endpoints\"];
        int count = 0;
        for (const auto& endpoint : endpoints) {
            if (count >= 3) break;
            std::cout << \"   \" << endpoint[\"path\"] << \": \" 
                      << endpoint[\"request_count\"] << \" 请求, 平均 \"
                      << endpoint[\"avg_duration_ms\"] << \"ms\" << std::endl;
            count++;
        }
        
        std::cout << \"\\n✅ Phase 7 实时监控演示成功完成！\" << std::endl;
        
    } catch (const std::exception& e) {
        std::cerr << \"❌ 错误: \" << e.what() << std::endl;
        return 1;
    }
    
    return 0;
}
