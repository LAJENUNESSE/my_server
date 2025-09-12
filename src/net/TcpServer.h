#pragma once

#include "EventLoop.h"
#include "Acceptor.h"
#include "InetAddress.h"
#include "EventLoopThreadPool.h"
#include "TcpConnection.h"
#include "SslContext.h"
#include <functional>
#include <string>
#include <memory>
#include <atomic>
#include <map>

class TcpConnection;
class HttpRequest;
class HttpResponse;
namespace net { class WebSocketManager; }


class TcpServer
{
public:
    using ThreadInitCallback = std::function<void(EventLoop *)>;

    enum Option
    {
        kNoReusePort,
        kReusePort
    };

    TcpServer(EventLoop *loop, const InetAddress &listenAddr,
              const std::string &nameArg, bool ssl = false);
    ~TcpServer();

    void setThreadInitCallback(const ThreadInitCallback &cb) { threadInitCallback_ = cb; }
    void setConnectionCallback(const TcpConnection::ConnectionCallback &cb) { connectionCallback_ = cb; }
    // void setMessageCallback(const TcpConnection::MessageCallback &cb) { messageCallback_ = cb; }
    using HttpCallback = std::function<void(const HttpRequest &, HttpResponse *)>;
    void setHttpCallback(const HttpCallback &cb) { httpCallback_ = cb; }
    void setWriteCompleteCallback(const TcpConnection::WriteCompleteCallback &cb) { writeCompleteCallback_ = cb; }
    void setWebSocketManager(std::shared_ptr<net::WebSocketManager> manager) { webSocketManager_ = manager; }

    void setThreadNum(int numThreads);
    void start();

private:
    void newConnection(int sockfd, const InetAddress &peerAddr);
    void removeConnection(const std::shared_ptr<TcpConnection> &conn);
    void removeConnectionInLoop(const std::shared_ptr<TcpConnection> &conn);

    using ConnectionMap = std::map<std::string, std::shared_ptr<TcpConnection>>;

    EventLoop *loop_;
    const std::string ipPort_;
    const std::string name_;
    const bool ssl_;
    std::unique_ptr<Acceptor> acceptor_;
    std::shared_ptr<EventLoopThreadPool> threadPool_;
    std::unique_ptr<SslContext> sslContext_;

    TcpConnection::ConnectionCallback connectionCallback_;
    // TcpConnection::MessageCallback messageCallback_;
    HttpCallback httpCallback_;
    TcpConnection::WriteCompleteCallback writeCompleteCallback_;
    std::shared_ptr<net::WebSocketManager> webSocketManager_;

    ThreadInitCallback threadInitCallback_;
    std::atomic_int started_;

    int nextConnId_;
    ConnectionMap connections_;
};