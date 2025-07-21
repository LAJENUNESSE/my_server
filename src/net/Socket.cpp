#include "Socket.h"
#include "InetAddress.h"
#include "base/ErrorHandler.h"
#include <iostream>
#include <unistd.h>     // for close
#include <sys/socket.h> // for socket, bind, listen, accept, etc.
#include <strings.h>    // for bzero
#include <netinet/tcp.h>

using namespace ErrorHandling;

Socket::~Socket()
{
    if (sockfd_ >= 0)
    {
        close(sockfd_);
    }
}

void Socket::bindAddress(const InetAddress &localaddr)
{
    auto bindOperation = [this, &localaddr]() -> int {
        return bind(sockfd_, (sockaddr *)localaddr.getSockAddr(), sizeof(sockaddr_in));
    };
    
    int result = SystemCallErrorHandler::executeWithRetry(bindOperation, "bind", 3, 100);
    if (result != 0)
    {
        NetworkErrorHandler::handleBindError(errno, "Socket::bindAddress");
        std::cerr << "socket bind failed, errno: " << errno << std::endl;
        exit(EXIT_FAILURE);
    }
}

void Socket::listen()
{
    auto listenOperation = [this]() -> int {
        return ::listen(sockfd_, SOMAXCONN);
    };
    
    int result = SystemCallErrorHandler::executeWithRetry(listenOperation, "listen", 3, 100);
    if (result != 0)
    {
        NetworkErrorHandler::handleListenError(errno, "Socket::listen");
        std::cerr << "socket listen failed, errno: " << errno << std::endl;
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
        // 使用错误处理系统处理accept错误
        if (!NetworkErrorHandler::handleAcceptError(errno, "Socket::accept")) {
            std::cerr << "socket accept failed, errno: " << errno << std::endl;
        }
        
        // 对于文件描述符耗尽等资源问题，进行特殊处理
        if (errno == EMFILE || errno == ENFILE) {
            ResourceErrorHandler::handleFileDescriptorExhaustion("accept4() in Socket::accept");
        }
    }
    return connfd;
}

void Socket::shutdownWrite()
{
    if (shutdown(sockfd_, SHUT_WR) < 0)
    {
        SystemCallErrorHandler::handleError("shutdown", errno, ErrorLevel::WARNING, "Socket::shutdownWrite");
        std::cerr << "socket shutdownWrite failed, errno: " << errno << std::endl;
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