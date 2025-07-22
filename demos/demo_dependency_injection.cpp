#include "net/TcpServer.h"
#include "net/EventLoop.h"
#include "base/ServiceRegistry.h"
#include "http/HttpRouter.h"
#include "spdlog/spdlog.h"
#include <iostream>
#include <memory>

using namespace service;

/**
 * @brief 演示依赖注入系统的使用
 */
int main() {
    spdlog::set_level(spdlog::level::info);
    spdlog::info("Starting dependency injection demo server...");
    
    try {
        // 创建服务容器并注册所有服务
        auto container = ServiceRegistry::createDefaultContainer("config.json");
        
        // 解析各种服务来演示依赖注入
        auto authService = container->resolve<IAuthService>();
        auto logService = container->resolve<ILogService>();
        auto cacheService = container->resolve<ICacheService>();
        auto userAuthBusinessService = container->resolve<IBusinessService>("user_auth_business");
        
        // 输出服务信息
        std::cout << "\n=== Dependency Injection Demo ===\n";
        std::cout << "Registered services:\n";
        for (const auto& serviceName : container->getRegisteredServices()) {
            std::cout << "  - " << serviceName << "\n";
        }
        
        // 测试缓存服务
        std::cout << "\n=== Cache Service Test ===\n";
        cacheService->set("test_key", "Hello, DI!", 30);
        std::cout << "Set cache: test_key = 'Hello, DI!'\n";
        
        std::string cachedValue = cacheService->get("test_key");
        std::cout << "Get cache: test_key = '" << cachedValue << "'\n";
        
        auto cacheStats = cacheService->getStats();
        std::cout << "Cache stats:\n";
        for (const auto& stat : cacheStats) {
            std::cout << "  " << stat.first << ": " << stat.second << "\n";
        }
        
        // 测试认证服务
        std::cout << "\n=== Auth Service Test ===\n";
        auto authResult = authService->authenticate("admin", "password123");
        if (authResult.success) {
            std::cout << "Authentication successful!\n";
            std::cout << "Token: " << authResult.token.substr(0, 20) << "...\n";
            std::cout << "User ID: " << authResult.userId << "\n";
            std::cout << "Expires in: " << authResult.expiresIn << " seconds\n";
            
            // 验证token
            auto userInfo = authService->validateToken(authResult.token);
            if (userInfo) {
                std::cout << "Token validation successful!\n";
                std::cout << "Username: " << userInfo->username << "\n";
                std::cout << "Email: " << userInfo->email << "\n";
                std::cout << "Roles: ";
                for (const auto& role : userInfo->roles) {
                    std::cout << role << " ";
                }
                std::cout << "\n";
            }
        } else {
            std::cout << "Authentication failed: " << authResult.message << "\n";
        }
        
        // 启动HTTP服务器
        EventLoop loop;
        InetAddress listenAddr(8080);
        TcpServer server(&loop, listenAddr, "DIDemo");
        
        server.setThreadNum(2);         // 2个IO线程
        server.setBusinessThreadNum(4); // 4个业务线程
        
        // 创建路由器
        HttpRouter router;
        
        // 添加业务服务路由
        for (const auto& path : userAuthBusinessService->getSupportedPaths()) {
            router.addRoute(HttpRequest::kPost, path, 
                [userAuthBusinessService](const HttpRequest& req, HttpResponse* resp) {
                    userAuthBusinessService->handleRequest(req, *resp);
                });
        }
        
        // 添加服务状态查询路由
        router.addRoute(HttpRequest::kGet, "/api/services/status", 
            [&container](const HttpRequest& req, HttpResponse* resp) {
                nlohmann::json status;
                status["services"] = container->getRegisteredServices();
                status["timestamp"] = std::chrono::duration_cast<std::chrono::seconds>(
                    std::chrono::system_clock::now().time_since_epoch()).count();
                
                resp->setStatusCode(HttpResponse::k200Ok);
                resp->setContentType("application/json");
                resp->setBody(status.dump(2));
            });
        
        // 添加缓存统计路由
        router.addRoute(HttpRequest::kGet, "/api/cache/stats", 
            [&cacheService](const HttpRequest& req, HttpResponse* resp) {
                auto stats = cacheService->getStats();
                nlohmann::json statsJson(stats);
                
                resp->setStatusCode(HttpResponse::k200Ok);
                resp->setContentType("application/json");
                resp->setBody(statsJson.dump(2));
            });
        
        // 添加健康检查路由
        router.addRoute(HttpRequest::kGet, "/health", 
            [&logService](const HttpRequest& req, HttpResponse* resp) {
                logService->log(ILogService::LogLevel::Info, "Health check requested");
                
                nlohmann::json health;
                health["status"] = "healthy";
                health["timestamp"] = std::chrono::duration_cast<std::chrono::seconds>(
                    std::chrono::system_clock::now().time_since_epoch()).count();
                health["di_system"] = "active";
                
                resp->setStatusCode(HttpResponse::k200Ok);
                resp->setContentType("application/json");
                resp->setBody(health.dump(2));
            });
        
        // 静态文件服务
        router.serveStatic("/", "./www");
        
        server.setHttpCallback([&router](const HttpRequest& req, HttpResponse* resp) {
            router.route(req, resp);
        });
        
        std::cout << "\n=== HTTP Server Starting ===\n";
        std::cout << "Server running on http://localhost:8080\n";
        std::cout << "Available endpoints:\n";
        std::cout << "  POST /api/auth/login     - User login (DI-powered)\n";
        std::cout << "  POST /api/auth/validate  - Token validation\n";
        std::cout << "  POST /api/auth/refresh   - Token refresh\n";
        std::cout << "  POST /api/auth/logout    - User logout\n";
        std::cout << "  GET  /api/services/status - Service registry status\n";
        std::cout << "  GET  /api/cache/stats    - Cache statistics\n";
        std::cout << "  GET  /health             - Health check\n";
        std::cout << "  GET  /                   - Static files\n";
        
        std::cout << "\nTest with:\n";
        std::cout << "  # Login\n";
        std::cout << "  curl -X POST http://localhost:8080/api/auth/login \\\n";
        std::cout << "       -H 'Content-Type: application/json' \\\n";
        std::cout << "       -d '{\"username\":\"admin\",\"password\":\"password123\"}'\n\n";
        
        std::cout << "  # Check services\n";
        std::cout << "  curl http://localhost:8080/api/services/status\n\n";
        
        std::cout << "  # Cache stats\n";
        std::cout << "  curl http://localhost:8080/api/cache/stats\n\n";
        
        server.start();
        loop.loop();
        
        // 关闭所有服务
        container->shutdownServices();
        
    } catch (const std::exception& e) {
        spdlog::error("Error: {}", e.what());
        return 1;
    }
    
    return 0;
}
