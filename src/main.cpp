#include "net/TcpServer.h"
#include "net/EventLoop.h"
#include "net/InetAddress.h"
#include "spdlog/spdlog.h"
#include <string>

// 连接建立和断开时的回调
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

// 可读写事件回调
void onMessage(const std::shared_ptr<TcpConnection> &conn, const char *buf, size_t len)
{
    std::string message(buf, len);
    spdlog::info("Received message from {}: {}", conn->name(), message);
    // 实现 echo 服务，将收到的消息原样发回
    conn->send(message);
}

int main()
{
    EventLoop loop;
    InetAddress listenAddr(8888);
    TcpServer server(&loop, listenAddr, "EchoServer-01");

    // 注册回调函数
    server.setConnectionCallback(onConnection);
    server.setMessageCallback(onMessage);

    // 设置合适的 loop 线程数量
    server.setThreadNum(3);

    // 开启服务器
    server.start();

    // 开启底层 EventLoop 的循环
    loop.loop();

    return 0;
}