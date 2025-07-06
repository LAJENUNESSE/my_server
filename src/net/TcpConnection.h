#pragma once

#include "InetAddress.h"
#include "Socket.h"
#include "Channel.h"
#include "Buffer.h"
#include "base/TokenBucket.h" // 【新增】
#include <memory>
#include <string>
#include <atomic>
#include <functional>

#include "HttpContext.h"

class EventLoop;

class TcpConnection : public std::enable_shared_from_this<TcpConnection>
{
public:
    // ... (using 别名部分不变)
    using ConnectionCallback = std::function<void(const std::shared_ptr<TcpConnection> &)>;
    using CloseCallback = std::function<void(const std::shared_ptr<TcpConnection> &)>;
    using WriteCompleteCallback = std::function<void(const std::shared_ptr<TcpConnection> &)>;
    // using MessageCallback = std::function<void(const std::shared_ptr<TcpConnection> &, Buffer *buf)>;
    // 【修改】MessageCallback 的签名，传递 HttpRequest 对象
    using MessageCallback = std::function<void(const std::shared_ptr<TcpConnection>&, const HttpRequest&)>;

    TcpConnection(EventLoop *loop,
                  const std::string &name,
                  int sockfd,
                  const InetAddress &localAddr,
                  const InetAddress &peerAddr);
    ~TcpConnection();

    // ... (getters 和其他公有函数不变)
    EventLoop *getLoop() const { return loop_; }
    const std::string &name() const { return name_; }
    const InetAddress &localAddress() const { return localAddr_; }
    const InetAddress &peerAddress() const { return peerAddr_; }
    bool connected() const { return state_ == kConnected; }
    void send(const std::string &buf);
    void shutdown();
    void setConnectionCallback(const ConnectionCallback &cb) { connectionCallback_ = cb; }
    void setMessageCallback(const MessageCallback &cb) { messageCallback_ = cb; }
    void setWriteCompleteCallback(const WriteCompleteCallback &cb) { writeCompleteCallback_ = cb; }
    void setCloseCallback(const CloseCallback &cb) { closeCallback_ = cb; }

    void connectEstablished();
    void connectDestroyed();

    // 【新增】提供给外部的速率限制检查接口
    bool isRateLimited() { return !tokenBucket_.consume(); }

private:
    enum StateE
    {
        kDisconnected,
        kConnecting,
        kConnected,
        kDisconnecting
    };
    void setState(StateE state) { state_ = state; }
    void handleRead();
    void handleWrite();
    void handleClose();
    void handleError();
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
    MessageCallback messageCallback_;
    WriteCompleteCallback writeCompleteCallback_;
    CloseCallback closeCallback_;
    Buffer inputBuffer_;
    Buffer outputBuffer_;

    // 【新增】每个连接一个令牌桶
    TokenBucket tokenBucket_;
    // 【新增】每个连接都有一个 HttpContext 用于解析
    HttpContext context_;
};