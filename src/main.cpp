#include "net/TcpServer.h"
#include "net/EventLoop.h"
#include "net/InetAddress.h"
#include "net/TcpConnection.h" // 包含了 Buffer.h
#include "base/Config.h"
#include "spdlog/spdlog.h"
#include "net/HttpRequest.h"
#include <string>

// 【补全】连接建立和断开时的回调函数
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

// 【补全】可读事件回调函数
void onMessage(const std::shared_ptr<TcpConnection> &conn, const HttpRequest &req)
{
    spdlog::info("Received HttpRequest:");
    spdlog::info("Method: {}", static_cast<int>(req.method())); // 【修改】enum 强制转换成 int 进行打印操作
    spdlog::info("Path: {}", req.path());
    spdlog::info("Version: {}", static_cast<int>(req.getVersion())); // 同上
}

int main(int argc, char *argv[])
{
    // 程序启动时加载配置文件
    Config::instance().load("server.json");

    EventLoop loop;

    // 使用配置中的端口
    InetAddress listenAddr(Config::instance().getPort());
    TcpServer server(&loop, listenAddr, "Http-Server");

    server.setConnectionCallback(onConnection);
    server.setMessageCallback(onMessage);

    // 【关键修改】设置为 0，强制使用单线程模式进行调试
    // server.setThreadNum(0);

    // 设置线程数为 3，使用 3 个线程来进行测试
    server.setThreadNum(3);
    // 开启服务器
    server.start();

    // 开启底层 EventLoop 的循环
    loop.loop();

    return 0;
}