#include "net/TcpServer.h"
#include "net/EventLoop.h"
#include "base/BusinessService.h"
#include "http/HttpRouter.h"
#include "spdlog/spdlog.h"
#include "nlohmann/json.hpp"
#include <iostream>
#include <memory>
#include <thread>

// 全局业务服务
std::unique_ptr<UserAuthService> g_authService;

/**
 * @brief 新的登录处理函数 - 使用业务线程池
 */
void handleLoginAsync(const HttpRequest &req, HttpResponse *resp, TcpServer* server) {
    std::ostringstream oss;
    oss << std::this_thread::get_id();
    spdlog::info("Received async login request from IO thread: {}", oss.str());
    
    // 使用业务线程池异步处理
    server->executeBusinessAsync(req, resp, 
        [](const HttpRequest& request, HttpResponse* response, std::function<void()> ioCallback) {
            std::ostringstream oss;
            oss << std::this_thread::get_id();
            spdlog::info("Processing login in business thread: {}", oss.str());
            
            // 在业务线程中处理认证
            g_authService->handleRequest(request, *response);
            
            // 业务处理完成，调用IO回调
            ioCallback();
        });
}

/**
 * @brief 传统的同步处理函数（用于对比）
 */
void handleLoginSync(const HttpRequest &req, HttpResponse *resp) {
    std::ostringstream oss;
    oss << std::this_thread::get_id();
    spdlog::info("Processing sync login in IO thread: {}", oss.str());
    
    // 直接在IO线程中处理（会阻塞IO线程）
    g_authService->handleRequest(req, *resp);
}

/**
 * @brief 性能测试处理函数
 */
void handlePerformanceTest(const HttpRequest &req, HttpResponse *resp, TcpServer* server) {
    // 模拟重度计算任务
    server->submitBusinessTask([resp]() {
        std::ostringstream oss;
        oss << std::this_thread::get_id();
        spdlog::info("Heavy computation task running in business thread: {}", oss.str());
        
        // 模拟CPU密集型任务
        int result = 0;
        for (int i = 0; i < 10000000; ++i) {
            result += i * i;
        }
        
        // 构建响应
        nlohmann::json responseJson;
        responseJson["status"] = "success";
        responseJson["message"] = "Heavy computation completed";
        responseJson["result"] = result;
        responseJson["thread_id"] = oss.str();
        
        resp->setStatusCode(HttpResponse::k200Ok);
        resp->setContentType("application/json");
        resp->setBody(responseJson.dump());
    });
}

int main() {
    std::ostringstream main_oss;
    main_oss << std::this_thread::get_id();
    spdlog::info("Starting TcpServer with Business Thread Pool Demo");
    spdlog::info("Main thread: {}", main_oss.str());
    
    // 初始化业务服务
    g_authService = BusinessServiceFactory::createUserAuthService();
    
    EventLoop loop;
    InetAddress listenAddr(8080);
    TcpServer server(&loop, listenAddr, "BusinessThreadPoolDemo");
    
    // 配置线程池
    server.setThreadNum(2);           // 2个IO线程
    server.setBusinessThreadNum(4);   // 4个业务线程
    
    HttpRouter router;
    
    // 异步登录路由（推荐）
    router.addRoute(HttpRequest::kPost, "/api/login", 
        [&server](const HttpRequest& req, HttpResponse* resp) {
            handleLoginAsync(req, resp, &server);
        });
    
    // 同步登录路由（用于对比）
    router.addRoute(HttpRequest::kPost, "/api/login-sync", 
        [](const HttpRequest& req, HttpResponse* resp) {
            handleLoginSync(req, resp);
        });
    
    // 性能测试路由
    router.addRoute(HttpRequest::kPost, "/api/performance-test", 
        [&server](const HttpRequest& req, HttpResponse* resp) {
            handlePerformanceTest(req, resp, &server);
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
    
    server.start();
    loop.loop();
    
    return 0;
}
