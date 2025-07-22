#include "net/TcpServer.h"
#include "net/EventLoop.h"
#include "base/BusinessService.h"
#include "http/HttpRouter.h"
#include "spdlog/spdlog.h"
#include "nlohmann/json.hpp"
#include <iostream>
#include <memory>
#include <thread>

// 全局服务器引用，用于在处理器中访问业务线程池
TcpServer* g_server = nullptr;

/**
 * @brief 同步登录处理函数（对比用）
 * 直接在IO线程中执行业务逻辑，会阻塞IO线程
 */
void handleLoginSync(const HttpRequest& req, HttpResponse* resp) {
    std::ostringstream oss;
    oss << std::this_thread::get_id();
    spdlog::info("Handling login request synchronously in IO thread: {}", oss.str());
    
    // 模拟认证处理
    UserAuthService authService;
    auto authResult = authService.authenticateUser("admin", "password123");
    bool success = authResult.success;
    std::this_thread::sleep_for(std::chrono::milliseconds(50)); // 模拟耗时操作
    
    resp->setStatusCode(success ? HttpResponse::k200Ok : HttpResponse::k401Unauthorized);
    resp->setStatusMessage(success ? "OK" : "Unauthorized");
    resp->setContentType("application/json");
    
    if (success) {
        resp->setBody(R"({"status": "success", "message": "Login successful", "user": "admin"})");
        spdlog::info("Authentication successful for user: admin");
    } else {
        resp->setBody(R"({"status": "error", "message": "Authentication failed"})");
        spdlog::info("Authentication failed for user: admin");
    }
}

/**
 * @brief 异步登录处理函数 - 简化版本
 * 暂时返回临时响应，真正的业务结果在业务线程中处理并通过新连接发送
 */
void handleLoginAsync(const HttpRequest& req, HttpResponse* resp) {
    std::ostringstream oss;
    oss << std::this_thread::get_id();
    spdlog::info("Handling login request asynchronously in IO thread: {}", oss.str());
    
    // 立即返回临时响应
    resp->setStatusCode(HttpResponse::k200Ok);
    resp->setStatusMessage("Accepted");
    resp->setContentType("application/json");
    resp->setBody(R"({"status": "processing", "message": "Request is being processed asynchronously"})");
    
    // 异步处理业务逻辑
    if (g_server && g_server->getBusinessThreadPool()) {
        g_server->submitBusinessTask([]() {
            std::ostringstream oss2;
            oss2 << std::this_thread::get_id();
            spdlog::info("Processing login in business thread: {}", oss2.str());
            
            // 模拟认证处理
            UserAuthService authService;
            auto authResult = authService.authenticateUser("admin", "password123");
            bool success = authResult.success;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            
            if (success) {
                spdlog::info("Authentication successful for user: admin");
            } else {
                spdlog::info("Authentication failed for user: admin");
            }
            spdlog::info("Business logic completed successfully");
            
            // 注意：这里我们只是演示业务逻辑的执行
            // 在真实应用中，可能需要通过消息队列、WebSocket等方式通知客户端
        });
    }
}

/**
 * @brief 性能测试处理函数
 * 演示CPU密集型任务的异步处理
 */
void handlePerformanceTest(const HttpRequest& req, HttpResponse* resp) {
    std::ostringstream oss;
    oss << std::this_thread::get_id();
    spdlog::info("Handling performance test request in IO thread: {}", oss.str());
    
    resp->setStatusCode(HttpResponse::k200Ok);
    resp->setStatusMessage("Accepted");
    resp->setContentType("application/json");
    resp->setBody(R"({"status": "processing", "message": "Heavy computation started"})");
    
    // 异步执行CPU密集型任务
    if (g_server && g_server->getBusinessThreadPool()) {
        g_server->submitBusinessTask([]() {
            std::ostringstream oss2;
            oss2 << std::this_thread::get_id();
            spdlog::info("Starting heavy computation in business thread: {}", oss2.str());
            
            // 模拟CPU密集型计算
            long long sum = 0;
            for (int i = 0; i < 100000000; ++i) {
                sum += i;
            }
            
            spdlog::info("Heavy computation completed in business thread, result: {}", sum);
        });
    }
}

int main() {
    spdlog::set_level(spdlog::level::info);
    spdlog::info("Starting business thread pool demo server...");
    
    EventLoop loop;
    InetAddress listenAddr(8080);
    TcpServer server(&loop, listenAddr, "BusinessThreadPoolDemo");
    
    // 设置全局服务器引用
    g_server = &server;
    
    // 配置服务器
    server.setThreadNum(2);         // 2个IO线程
    server.setBusinessThreadNum(4); // 4个业务线程
    
    // 创建路由器
    HttpRouter router;
    
    // 异步登录路由（推荐）
    router.addRoute(HttpRequest::kPost, "/api/login", 
        [](const HttpRequest& req, HttpResponse* resp) {
            handleLoginAsync(req, resp);
        });
    
    // 同步登录路由（用于对比）
    router.addRoute(HttpRequest::kPost, "/api/login-sync", 
        [](const HttpRequest& req, HttpResponse* resp) {
            handleLoginSync(req, resp);
        });
    
    // 性能测试路由
    router.addRoute(HttpRequest::kPost, "/api/performance-test", 
        [](const HttpRequest& req, HttpResponse* resp) {
            handlePerformanceTest(req, resp);
        });
    
    // 简单的健康检查路由（在IO线程中快速响应）
    router.addRoute(HttpRequest::kGet, "/health", 
        [](const HttpRequest& req, HttpResponse* resp) {
            std::ostringstream oss;
            oss << std::this_thread::get_id();
            spdlog::info("Health check in IO thread: {}", oss.str());
            resp->setStatusCode(HttpResponse::k200Ok);
            resp->setContentType("application/json");
            resp->setBody(R"({"status":"healthy","timestamp":")" + 
                         std::to_string(std::chrono::duration_cast<std::chrono::seconds>(
                             std::chrono::system_clock::now().time_since_epoch()).count()) + "\"}");
        });
    
    // 静态文件服务
    router.serveStatic("/", "./www");
    
    server.setHttpCallback([&router](const HttpRequest& req, HttpResponse* resp) {
        router.route(req, resp);
    });
    
    std::cout << "Server running on http://localhost:8080\n";
    std::cout << "Available endpoints:\n";
    std::cout << "  POST /api/login       - Async login (uses business thread pool)\n";
    std::cout << "  POST /api/login-sync  - Sync login (blocks IO thread)\n";
    std::cout << "  POST /api/performance-test - Heavy computation test\n";
    std::cout << "  GET  /health          - Health check\n";
    std::cout << "  GET  /                - Static files\n";
    std::cout << "\nTest with:\n";
    std::cout << "  curl -X POST http://localhost:8080/api/login \\\n";
    std::cout << "       -H 'Content-Type: application/json' \\\n";
    std::cout << "       -d '{\"username\":\"admin\",\"password\":\"123456\"}'\n";
    std::cout << "\nNote: Async endpoints return 202 Accepted immediately,\n";
    std::cout << "      business logic runs in background threads.\n";
    
    server.start();
    loop.loop();
    
    return 0;
}
