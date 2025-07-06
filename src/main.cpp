#include "net/TcpServer.h"
#include "net/EventLoop.h"
#include "net/InetAddress.h"
#include "base/Config.h" // 【新增】
#include "spdlog/spdlog.h"
#include <string>

// ... onConnection 和 onMessage 回调函数不变 ...
void onConnection(const std::shared_ptr<TcpConnection> &conn) { /* ... */ }
void onMessage(const std::shared_ptr<TcpConnection> &conn, Buffer *buf) { /* ... */ }

int main(int argc, char *argv[])
{
    // 【新增】程序启动时加载配置文件
    Config::instance().load("server.json");

    EventLoop loop;
    // 【修改】使用配置中的端口
    InetAddress listenAddr(Config::instance().getPort());
    TcpServer server(&loop, listenAddr, "Config-EchoServer");

    server.setConnectionCallback(onConnection);
    server.setMessageCallback(onMessage);

    // 【修改】使用配置中的线程数
    server.setThreadNum(Config::instance().getThreadNum());

    server.start();
    loop.loop();

    return 0;
}