#pragma once

#include "InetAddress.h"
#include "Socket.h"
#include "Channel.h"
#include "Buffer.h"
#include "base/TokenBucket.h"
#include "http/HttpContext.h"
#include "http/HttpRequest.h" // 【关键修复】包含完整的 HttpRequest 定义
#include <memory>
#include <string>
#include <atomic>
#include <functional>
#include <openssl/ssl.h>

class EventLoop;
class HttpResponse;

class TcpConnection : public std::enable_shared_from_this<TcpConnection>
{
public:
    using ConnectionCallback = std::function<void(const std::shared_ptr<TcpConnection> &)>;
    using CloseCallback = std::function<void(const std::shared_ptr<TcpConnection> &)>;
    using WriteCompleteCallback = std::function<void(const std::shared_ptr<TcpConnection> &)>;
    // using MessageCallback = std::function<void(const std::shared_ptr<TcpConnection> &, const HttpRequest &)>; // 参数是 HttpRequest
    using HttpCallback = std::function<void(const HttpRequest &, HttpResponse *)>;

    TcpConnection(EventLoop *loop,
                  const std::string &name,
                  int sockfd,
                  const InetAddress &localAddr,
                  const InetAddress &peerAddr,
                  SSL *ssl);
    ~TcpConnection();

    EventLoop *getLoop() const { return loop_; }
    const std::string &name() const { return name_; }
    const InetAddress &localAddress() const { return localAddr_; }
    const InetAddress &peerAddress() const { return peerAddr_; }

    bool connected() const { return state_ == kConnected; }

    void send(const std::string &buf);
    void shutdown();

    void setConnectionCallback(const ConnectionCallback &cb) { connectionCallback_ = cb; }
    // void setMessageCallback(const MessageCallback &cb) { messageCallback_ = cb; }
    void setHttpCallback(const HttpCallback &cb) { httpCallback_ = cb; }
    void setWriteCompleteCallback(const WriteCompleteCallback &cb) { writeCompleteCallback_ = cb; }
    void setCloseCallback(const CloseCallback &cb) { closeCallback_ = cb; }

    void connectEstablished();
    void connectDestroyed();

    bool isRateLimited() { return !tokenBucket_.consume(); }

private:
    enum StateE
    {
        kDisconnected,
        kConnecting,
        kHandshaking,
        kConnected,
        kDisconnecting
    };
    void setState(StateE state) { state_ = state; }

    void handleRead();
    void handleWrite();
    void handleClose();
    void handleError();
    void handleHandshake(); // 【关键修复】在此声明

    void sendInLoop(const void *message, size_t len);
    void shutdownInLoop();

    EventLoop *loop_;
    const std::string name_;
    std::atomic<int> state_;
    bool reading_;

    std::unique_ptr<Socket> socket_;
    std::unique_ptr<Channel> channel_;

    const InetAddress localAddr_;
    const InetAddress peerAddr_;

    ConnectionCallback connectionCallback_;
    // MessageCallback messageCallback_;
    HttpCallback httpCallback_;
    WriteCompleteCallback writeCompleteCallback_;
    CloseCallback closeCallback_;

    Buffer inputBuffer_;
    Buffer outputBuffer_;

    HttpContext context_;
    TokenBucket tokenBucket_;
    std::unique_ptr<SSL, decltype(&::SSL_free)> ssl_;
};