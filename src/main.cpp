#include "net/TcpServer.h"
#include "net/EventLoop.h"
#include "net/InetAddress.h"
#include "net/HttpRouter.h"
#include "net/TcpConnection.h"
#include "net/HttpRequest.h"
#include "net/HttpResponse.h"
#include "base/Config.h"
#include "base/ServiceContainer.h"
#include "base/ApplicationService.h"
#include "base/UserAuthService.h"
#include "base/MetricsService.h"
#include "spdlog/spdlog.h"
#include "nlohmann/json.hpp"
#include <string>
#include <functional>
#include <memory>

// =================================================================
// Service Setup and Initialization
// =================================================================

/**
 * @brief 初始化依赖注入容器和所有服务
 * @return 配置好的服务容器
 */
std::shared_ptr<base::ServiceContainer> setupServices() {
    auto container = std::make_shared<base::ServiceContainer>();
    
    // 注册指标服务
    auto metricsService = std::make_shared<base::MetricsService>();
    container->registerSingleton<base::MetricsService>(metricsService);
    
    // 注册用户认证服务
    auto userAuthService = std::make_shared<base::SimpleUserAuthService>();
    container->registerSingleton<base::IUserAuthService>(userAuthService);
    
    // 注册应用服务
    auto appService = std::make_shared<base::ApplicationService>(container);
    container->registerSingleton<base::ApplicationService>(appService);
    
    spdlog::info("All services initialized successfully");
    return container;
}

// =================================================================
// Network Callbacks
// =================================================================

/**
 * @brief 创建带有指标记录功能的连接回调
 * @param metricsService 指标服务
 * @return 连接回调函数
 */
std::function<void(const std::shared_ptr<TcpConnection>&)> 
createConnectionCallback(std::shared_ptr<base::MetricsService> metricsService) {
    return [metricsService](const std::shared_ptr<TcpConnection>& conn) {
        if (conn->connected()) {
            spdlog::info("Connection UP : {}", conn->peerAddress().toIpPort());
            metricsService->recordConnection();
        } else {
            spdlog::info("Connection DOWN : {}", conn->peerAddress().toIpPort());
            metricsService->recordDisconnection();
        }
    };
}

// =================================================================
// Route Setup
// =================================================================

/**
 * @brief 配置HTTP路由
 * @param router HTTP路由器
 * @param appService 应用服务实例
 */
void setupRoutes(HttpRouter& router, std::shared_ptr<base::ApplicationService> appService) {
    auto metricsMiddleware = appService->getMetricsMiddleware();
    
    // 使用指标中间件包装路由处理函数
    router.addRoute(HttpRequest::kGet, "/", 
        metricsMiddleware->wrapHandler([appService](const HttpRequest& req, HttpResponse* resp) {
            appService->handleHomepage(req, resp);
        }));
    
    router.addRoute(HttpRequest::kGet, "/hello", 
        metricsMiddleware->wrapHandler([appService](const HttpRequest& req, HttpResponse* resp) {
            appService->handleHello(req, resp);
        }));
    
    router.addRoute(HttpRequest::kPost, "/api/login", 
        metricsMiddleware->wrapHandler([appService](const HttpRequest& req, HttpResponse* resp) {
            appService->handleLogin(req, resp);
        }));
    
    // 添加指标端点 - 这个不需要包装，因为它就是输出指标的
    router.addRoute(HttpRequest::kGet, "/metrics", 
        [appService](const HttpRequest& req, HttpResponse* resp) {
            appService->handleMetrics(req, resp);
        });
    
    spdlog::info("HTTP routes configured successfully with metrics middleware");
}

// =================================================================
// main function
// =================================================================

int main(int argc, char *argv[])
{
    // 初始化日志和配置
    spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] %v");
    Config::instance().load("server.json");
    spdlog::info("Starting HTTP server with dependency injection...");

    try {
        // 初始化服务容器和所有服务
        auto serviceContainer = setupServices();
        auto appService = serviceContainer->getService<base::ApplicationService>();
        auto metricsService = serviceContainer->getService<base::MetricsService>();

        // 创建事件循环和网络组件
        EventLoop loop;
        InetAddress listenAddr(Config::instance().getPort());
        TcpServer server(&loop, listenAddr, "EnhancedHttpServer");

        // 创建HTTP路由器并配置路由
        HttpRouter router;
        setupRoutes(router, appService);

        // 设置服务器回调
        auto connectionCallback = createConnectionCallback(metricsService);
        server.setConnectionCallback(connectionCallback);
        server.setHttpCallback(std::bind(&HttpRouter::route, &router, 
                                       std::placeholders::_1, std::placeholders::_2));

        // 配置线程池并启动服务器
        server.setThreadNum(Config::instance().getThreadNum());
        spdlog::info("Server configured with {} threads", Config::instance().getThreadNum());
        
        server.start();
        spdlog::info("HTTP server started on port {}", Config::instance().getPort());
        
        loop.loop();
    } catch (const std::exception& e) {
        spdlog::error("Server startup failed: {}", e.what());
        return 1;
    }

    return 0;
}