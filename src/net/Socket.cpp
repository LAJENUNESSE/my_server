#include "Socket.h"
#include "InetAddress.h"
#include "spdlog/spdlog.h"
#include <unistd.h>     // for close
#include <sys/socket.h> // for socket, bind, listen, accept, etc.
#include <strings.h>    // for bzero
#include <netinet/tcp.h>

Socket::~Socket()
{
    if (sockfd_ >= 0)
    {
        close(sockfd_);
    }
}

void Socket::bindAddress(const InetAddress &localaddr)
{
    if (bind(sockfd_, (sockaddr *)localaddr.getSockAddr(), sizeof(sockaddr_in)) != 0)
    {
        // 记录严重错误日志并退出
        spdlog::critical("socket bind failed, errno: {}", errno);
        exit(EXIT_FAILURE);
    }
}

void Socket::listen()
{
    if (::listen(sockfd_, SOMAXCONN) != 0)
    {
        spdlog::critical("socket listen failed, errno: {}", errno);
        exit(EXIT_FAILURE);
    }
}

int Socket::accept(InetAddress *peeraddr)
{
    sockaddr_in addr;
    socklen_t len = sizeof(addr);
    bzero(&addr, sizeof(addr));

    int connfd = ::accept4(sockfd_, (sockaddr *)&addr, &len, SOCK_NONBLOCK | SOCK_CLOEXEC);
    if (connfd >= 0)
    {
        *peeraddr = InetAddress(addr);
    }
    else
    {
        spdlog::error("socket accept failed, errno: {}", errno);
    }
    return connfd;
}

void Socket::shutdownWrite()
{
    if (shutdown(sockfd_, SHUT_WR) < 0)
    {
        spdlog::error("socket shutdownWrite failed, errno: {}", errno);
    }
}

void Socket::setTcpNoDelay(bool on)
{
    int optval = on ? 1 : 0;
    setsockopt(sockfd_, IPPROTO_TCP, TCP_NODELAY, &optval, sizeof(optval));
}

void Socket::setReuseAddr(bool on)
{
    int optval = on ? 1 : 0;
    setsockopt(sockfd_, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval));
}

void Socket::setReusePort(bool on)
{
    int optval = on ? 1 : 0;
    setsockopt(sockfd_, SOL_SOCKET, SO_REUSEPORT, &optval, sizeof(optval));
}

void Socket::setKeepAlive(bool on)
{
    int optval = on ? 1 : 0;
    setsockopt(sockfd_, SOL_SOCKET, SO_KEEPALIVE, &optval, sizeof(optval));
}