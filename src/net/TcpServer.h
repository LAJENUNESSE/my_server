#pragma once

#include "EventLoop.h"
#include "Acceptor.h"
#include "InetAddress.h"
#include "EventLoopThreadPool.h"
#include "TcpConnection.h"

#include <functional>
#include <string>
#include <memory>
#include <atomic>
#include <map>

class TcpServer
{
public:
    using ThreadInitCallback = std::function<void(EventLoop *)>;

    enum Option
    {
        kNoReusePort,
        kReusePort,
    };

    TcpServer(EventLoop *loop, const InetAddress &listenAddr, const std::string &nameArg, Option option = kNoReusePort);
    ~TcpServer();

    void setThreadInitCallback(const ThreadInitCallback &cb) { threadInitCallback_ = cb; }
    void setConnectionCallback(const TcpConnection::ConnectionCallback &cb) { connectionCallback_ = cb; }
    void setMessageCallback(const TcpConnection::MessageCallback &cb) { messageCallback_ = cb; }
    void setWriteCompleteCallback(const TcpConnection::WriteCompleteCallback &cb) { writeCompleteCallback_ = cb; }

    void setThreadNum(int numThreads);

    void start();

private:
    // 在 baseLoop 中执行
    void newConnection(int sockfd, const InetAddress &peerAddr);
    // 在 baseLoop 中执行
    void removeConnection(const std::shared_ptr<TcpConnection> &conn);
    // 在 baseLoop 中执行
    void removeConnectionInLoop(const std::shared_ptr<TcpConnection> &conn);

    using ConnectionMap = std::map<std::string, std::shared_ptr<TcpConnection>>;

    EventLoop *loop_;
    const std::string ipPort_;
    const std::string name_;
    std::unique_ptr<Acceptor> acceptor_;
    std::shared_ptr<EventLoopThreadPool> threadPool_;

    TcpConnection::ConnectionCallback connectionCallback_;
    TcpConnection::MessageCallback messageCallback_;
    TcpConnection::WriteCompleteCallback writeCompleteCallback_;

    ThreadInitCallback threadInitCallback_;
    std::atomic_int started_;

    int nextConnId_;
    ConnectionMap connections_;
};