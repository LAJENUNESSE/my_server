#pragma once

#include "EventLoop.h"
#include "Acceptor.h"
#include "InetAddress.h"
#include "EventLoopThreadPool.h"
#include "TcpConnection.h"
#include "SslContext.h"
#include "base/thread_pool/ThreadPool.h"
#include <functional>
#include <string>
#include <memory>
#include <atomic>
#include <map>

class TcpConnection;
class HttpRequest;
class HttpResponse;


class TcpServer
{
public:
    using ThreadInitCallback = std::function<void(EventLoop *)>;
    
    // 业务处理回调类型
    using BusinessCallback = std::function<void()>;
    using AsyncBusinessCallback = std::function<void(const HttpRequest&, HttpResponse*, std::function<void()>)>;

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

    void setThreadNum(int numThreads);
    
    // 设置业务线程池大小
    void setBusinessThreadNum(int numThreads);
    
    // 获取业务线程池（用于测试和调试）
    ThreadPool* getBusinessThreadPool() const { return businessThreadPool_.get(); }
    
    // 提交业务任务到线程池
    template<typename F, typename... Args>
    auto submitBusinessTask(F&& f, Args&&... args) -> std::future<typename std::invoke_result<F, Args...>::type>;
    
    // 异步执行业务逻辑，完成后在IO线程中执行回调
    void executeBusinessAsync(const HttpRequest& req, HttpResponse* resp, AsyncBusinessCallback callback);
    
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
    std::unique_ptr<ThreadPool> businessThreadPool_;  // 业务线程池
    std::unique_ptr<SslContext> sslContext_;

    TcpConnection::ConnectionCallback connectionCallback_;
    // TcpConnection::MessageCallback messageCallback_;
    HttpCallback httpCallback_;
    TcpConnection::WriteCompleteCallback writeCompleteCallback_;

    ThreadInitCallback threadInitCallback_;
    std::atomic_int started_;

    int nextConnId_;
    ConnectionMap connections_;
};

// 模板方法实现
template<typename F, typename... Args>
auto TcpServer::submitBusinessTask(F&& f, Args&&... args) -> std::future<typename std::invoke_result<F, Args...>::type> {
    if (!businessThreadPool_) {
        throw std::runtime_error("Business thread pool not initialized");
    }
    return businessThreadPool_->enqueue(std::forward<F>(f), std::forward<Args>(args)...);
}