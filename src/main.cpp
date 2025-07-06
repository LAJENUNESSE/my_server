#include "net/TcpServer.h"
#include "net/EventLoop.h"
#include "net/InetAddress.h"
#include "spdlog/spdlog.h"
#include <string>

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

// 【修改】使用速率限制的可读事件回调
void onMessage(const std::shared_ptr<TcpConnection> &conn, Buffer *buf)
{
    // 检查是否被速率限制
    if (conn->isRateLimited())
    {
        spdlog::warn("Connection {} is rate limited. Message dropped.", conn->name());
        conn->send("Request too frequent! Please try again later.\r\n");
        buf->retrieveAll(); // 丢弃缓冲区中的数据
        return;
    }

    std::string message = buf->retrieveAllAsString();
    spdlog::info("Received message from {}: {}", conn->name(), message);

    // 实现 echo 服务
    conn->send(message);
}

int main()
{
    EventLoop loop;
    InetAddress listenAddr(8888);
    TcpServer server(&loop, listenAddr, "RateLimit-EchoServer");

    server.setConnectionCallback(onConnection);
    server.setMessageCallback(onMessage);
    server.setThreadNum(3);
    server.start();

    loop.loop();

    return 0;
}