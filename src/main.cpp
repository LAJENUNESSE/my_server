#include "net/TcpServer.h"
#include "net/EventLoop.h"
#include "net/InetAddress.h"
#include "net/TcpConnection.h"
#include "net/HttpRequest.h"
#include "net/HttpResponse.h"
#include "base/Config.h"
#include "spdlog/spdlog.h"
#include <string>
#include <functional>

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

// HTTP 请求到来的回调
void onHttpRequest(const std::shared_ptr<TcpConnection> &conn, const HttpRequest &req)
{
    const std::string &path = req.path();
    spdlog::info("Receive request for path: {}", path);

    HttpResponse response(false); // 默认非关闭连接

    if (path == "/")
    {
        response.setStatusCode(HttpResponse::k200Ok);
        response.setStatusMessage("OK");
        response.setContentType("text/html; charset=utf-8");
        std::string body = "<html><head><title>my_server</title></head>"
                           "<body><h1>Hello, World!</h1>"
                           "<p>This is your C++ server.</p></body></html>";
        response.setBody(body);
    }
    else if (path == "/hello")
    {
        response.setStatusCode(HttpResponse::k200Ok);
        response.setStatusMessage("OK");
        response.setContentType("text/plain");
        response.setBody("hello, world!\n");
    }
    else
    {
        response.setStatusCode(HttpResponse::k404NotFound);
        response.setStatusMessage("Not Found");
        response.setCloseConnection(true); // 404 后关闭连接
        response.setBody("<html><body><h1>404 - Not Found</h1></body></html>");
    }

    Buffer buf;
    response.appendToBuffer(&buf);
    conn->send(buf.retrieveAllAsString());

    if (response.closeConnection())
    {
        conn->shutdown();
    }
}

int main(int argc, char *argv[])
{
    Config::instance().load("server.json");

    EventLoop loop;
    InetAddress listenAddr(Config::instance().getPort());
    TcpServer server(&loop, listenAddr, "HttpServer");

    server.setConnectionCallback(onConnection);
    // 【修改】回调函数改为 onHttpRequest
    server.setMessageCallback(std::bind(&onHttpRequest, std::placeholders::_1, std::placeholders::_2));

    server.setThreadNum(Config::instance().getThreadNum());
    server.start();
    loop.loop();

    return 0;
}