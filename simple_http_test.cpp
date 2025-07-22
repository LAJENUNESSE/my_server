#include "net/TcpServer.h"
#include "net/EventLoop.h"
#include "http/HttpRouter.h"
#include "spdlog/spdlog.h"
#include <iostream>

int main() {
    spdlog::info("Starting Simple HTTP Test Server");
    
    EventLoop loop;
    InetAddress listenAddr(8080);
    TcpServer server(&loop, listenAddr, "SimpleHTTPTest");
    
    // 配置线程池
    server.setThreadNum(1);           // 1个IO线程
    
    // 设置连接回调 - 监控连接状态
    server.setConnectionCallback([](const std::shared_ptr<TcpConnection>& conn) {
        if (conn->connected()) {
            spdlog::info("New connection established from {}", conn->peerAddress().toIpPort());
        } else {
            spdlog::info("Connection from {} is closing", conn->peerAddress().toIpPort());
        }
    });
    
    HttpRouter router;
    
    // 简单的健康检查路由
    router.addRoute(HttpRequest::kGet, "/health", 
        [](const HttpRequest& req, HttpResponse* resp) {
            spdlog::info("Health check request received");
            resp->setStatusCode(HttpResponse::k200Ok);
            resp->setContentType("application/json");
            resp->setBody(R"({"status":"healthy"})");
            spdlog::info("Health check response set");
        });
    
    server.setHttpCallback([&router](const HttpRequest& req, HttpResponse* resp) {
        spdlog::info("HTTP callback triggered: {} {}", 
                    static_cast<int>(req.method()), req.path());
        router.route(req, resp);
    });
    
    std::cout << "Simple HTTP server running on http://localhost:8080\n";
    std::cout << "Test with: curl -X GET http://localhost:8080/health\n";
    
    server.start();
    loop.loop();
    
    return 0;
}
