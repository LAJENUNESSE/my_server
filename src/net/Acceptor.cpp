#include "Acceptor.h"
#include "EventLoop.h"
#include "InetAddress.h"
#include "base/ErrorHandler.h"
#include <iostream>

using namespace ErrorHandling;

static int createNonblocking() {
    auto socketOperation = []() -> int {
        return ::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    };
    
    int sockfd = SystemCallErrorHandler::executeWithRetry(socketOperation, "socket", 3, 100);
    if (sockfd < 0) {
        NetworkErrorHandler::handleSocketError(errno, "Failed to create listening socket");
        std::cerr << "listen socket create err: " << errno << std::endl;
    }
    return sockfd;
}

Acceptor::Acceptor(EventLoop* loop, const InetAddress& listenAddr, bool reuseport)
    : loop_(loop),
      acceptSocket_(createNonblocking()),
      acceptChannel_(loop, acceptSocket_.fd()),
      listening_(false) {
    acceptSocket_.setReuseAddr(true);
    acceptSocket_.setReusePort(reuseport);
    acceptSocket_.bindAddress(listenAddr);
    // TcpServer::start() Acceptor.listen
    // 如果有新用户连接，要执行一个回调（connfd->channel->subloop）
    // baseLoop => acceptChannel_(listenfd) =>
    acceptChannel_.setReadCallback(std::bind(&Acceptor::handleRead, this));
}

Acceptor::~Acceptor() {
    acceptChannel_.disableAll();
    acceptChannel_.remove();
}

void Acceptor::listen() {
    listening_ = true;
    acceptSocket_.listen();
    acceptChannel_.enableReading(); // acceptChannel_ => Poller
}

// listenfd 有事件发生了，就是有新用户连接了
void Acceptor::handleRead() {
    InetAddress peerAddr;
    int connfd = acceptSocket_.accept(&peerAddr);
    if (connfd >= 0) {
        if (newConnectionCallback_) {
            newConnectionCallback_(connfd, peerAddr); // 轮询找到 subloop，唤醒，分发当前的新客户端的 Channel
        } else {
            ::close(connfd);
        }
    } else {
        // 使用错误处理系统处理accept错误
        if (!NetworkErrorHandler::handleAcceptError(errno, "Acceptor::handleRead")) {
            std::cerr << "accept err: " << errno << std::endl;
        }
        // 对于EMFILE/ENFILE等资源耗尽错误，进行特殊处理
        if (errno == EMFILE || errno == ENFILE) {
            ResourceErrorHandler::handleFileDescriptorExhaustion("accept() in Acceptor::handleRead");
        }
    }
}
