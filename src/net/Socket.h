#pragma once

class InetAddress; // 前向声明

// 封装 socket fd
class Socket
{
public:
    explicit Socket(int sockfd) : sockfd_(sockfd) {}
    ~Socket(); // 在析构函数中关闭 sockfd

    int fd() const { return sockfd_; }

    void bindAddress(const InetAddress &localaddr);
    void listen();

    // 接受新连接，返回一个 connfd
    // connaddr 用于传出客户端的地址信息
    int accept(InetAddress *peeraddr);

    // 关闭写端
    void shutdownWrite();

    // 以下是配置 socket 选项的函数
    void setTcpNoDelay(bool on);
    void setReuseAddr(bool on);
    void setReusePort(bool on);
    void setKeepAlive(bool on);

private:
    const int sockfd_;
};