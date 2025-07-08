#include "net/TcpServer.h"
#include "net/EventLoop.h"
#include "net/InetAddress.h"
#include "net/HttpRouter.h"
#include "net/TcpConnection.h"
#include "net/HttpRequest.h"
#include "net/HttpResponse.h"
#include "base/Config.h"
#include "spdlog/spdlog.h"
#include "nlohmann/json.hpp"
#include <string>
#include <functional>

// =================================================================
// Callbacks and Route Handlers
// =================================================================

// 连接回调
void onConnection(const std::shared_ptr<TcpConnection> &conn)
{
    if (conn->connected())
    {
        spdlog::info("Connection UP : {}", conn->peerAddress().toIpPort());
    }
    else
    {
        spdlog::info("Connection DOWN : {}", conn->peerAddress().toIpPort());
    }
}

// 路由处理函数: 主页
void handleHomepage(const HttpRequest &req, HttpResponse *resp)
{
    resp->setStatusCode(HttpResponse::k200Ok);
    resp->setStatusMessage("OK");
    resp->setContentType("text/html; charset=utf-8");
    resp->setBody("<html><body><h1>Homepage</h1><p>Welcome!</p></body></html>");
}

// 路由处理函数: /hello
void handleHello(const HttpRequest &req, HttpResponse *resp)
{
    resp->setStatusCode(HttpResponse::k200Ok);
    resp->setStatusMessage("OK");
    resp->setContentType("text/plain");
    resp->setBody("Hello, this is /hello path.");
}

// 路由处理函数: 登录
void handleLogin(const HttpRequest &req, HttpResponse *resp)
{
    // 检查请求方法是否为 POST
    if (req.method() != HttpRequest::kPost)
    {
        resp->setStatusCode(HttpResponse::k400BadRequest);
        resp->setBody("<html><body><h1>400 - Bad Request</h1><p>Please use POST method.</p></body></html>");
        return;
    }

    // 检查 Content-Type 是否为 application/json
    if (req.getHeader("Content-Type") != "application/json")
    {
        resp->setStatusCode(HttpResponse::k400BadRequest);
        resp->setBody("<html><body><h1>400 - Bad Request</h1><p>Content-Type must be application/json.</p></body></html>");
        return;
    }

    try
    {
        // 解析 JSON
        auto jsonData = nlohmann::json::parse(req.body());
        std::string username = jsonData.value("username", "");
        std::string password = jsonData.value("password", "");

        spdlog::info("Login attempt: username={}, password={}", username, password);

        // 【模拟业务逻辑】简单验证
        if (username == "admin" && password == "123456")
        {
            resp->setStatusCode(HttpResponse::k200Ok);
            resp->setContentType("application/json");
            resp->setBody("{\"status\":\"ok\", \"message\":\"Login successful!\"}");
        }
        else
        {
            resp->setStatusCode(HttpResponse::k401Unauthorized); // 需要在 HttpResponse.h 中添加 401
            resp->setContentType("application/json");
            resp->setBody("{\"status\":\"error\", \"message\":\"Invalid username or password\"}");
        }
    }
    catch (const nlohmann::json::parse_error &e)
    {
        resp->setStatusCode(HttpResponse::k400BadRequest);
        resp->setBody("{\"status\":\"error\", \"message\":\"Invalid JSON format.\"}");
    }
}

// =================================================================
// main function
// =================================================================

int main(int argc, char *argv[])
{
    spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] %v");
    Config::instance().load("server.json");

    EventLoop loop;
    InetAddress listenAddr(Config::instance().getPort());

    HttpRouter router; // 创建路由器
    // 添加路由规则
    router.addRoute(HttpRequest::kGet, "/", handleHomepage);
    router.addRoute(HttpRequest::kGet, "/hello", handleHello);
    router.addRoute(HttpRequest::kPost, "/api/login", handleLogin);
    
    // 将路由器的 route 方法设置为主回调
    TcpServer server(&loop, listenAddr, "HttpRouterServer");

    // 【关键】设置所有需要的顶级回调
    server.setConnectionCallback(onConnection);
    server.setHttpCallback(std::bind(&HttpRouter::route, &router, std::placeholders::_1, std::placeholders::_2));

    server.setThreadNum(Config::instance().getThreadNum());
    server.start();
    loop.loop();

    return 0;
}