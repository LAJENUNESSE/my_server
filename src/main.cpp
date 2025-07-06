#include "net/TcpServer.h"
#include "net/EventLoop.h"
#include "net/InetAddress.h"
#include "net/TcpConnection.h" // 包含了 Buffer.h
#include "base/Config.h"
#include "spdlog/spdlog.h"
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
void onMessage(const std::shared_ptr<TcpConnection> &conn, Buffer *buf)
{
    // 从 buffer 中取出所有可读数据
    std::string message = buf->retrieveAllAsString();
    spdlog::info("Received message from {}: {}", conn->name(), message);

    // 实现 echo 服务，将收到的消息原样发回
    conn->send(message);
}

int main(int argc, char *argv[])
{
    // 程序启动时加载配置文件
    Config::instance().load("server.json");

    EventLoop loop;

    // 使用配置中的端口
    InetAddress listenAddr(Config::instance().getPort());
    TcpServer server(&loop, listenAddr, "MultiThread-EchoServer");

    server.setConnectionCallback(onConnection);
    server.setMessageCallback(onMessage);

    // 【关键修改】设置为 0，强制使用单线程模式进行调试
    //server.setThreadNum(0);

    // 设置线程数为 3，使用 3 个线程来进行测试
    server.setThreadNum(3);
    // 开启服务器
    server.start();

    // 开启底层 EventLoop 的循环
    loop.loop();

    return 0;
}