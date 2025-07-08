#include "net/TcpServer.h"
#include "net/EventLoop.h"
#include "net/InetAddress.h"
#include "net/HttpRouter.h"
#include "net/TcpConnection.h"
#include "net/HttpRequest.h"
#include "net/HttpResponse.h"
#include "base/Config.h"
#include "spdlog/spdlog.h"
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