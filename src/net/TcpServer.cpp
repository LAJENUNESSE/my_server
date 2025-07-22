#include "TcpServer.h"
#include "spdlog/spdlog.h"
#include <strings.h>

TcpServer::TcpServer(EventLoop *loop,
                     const InetAddress &listenAddr,
                     const std::string &nameArg,
                     bool ssl) // 默认为 false
    : loop_(loop),
      ipPort_(listenAddr.toIpPort()),
      name_(nameArg),
      acceptor_(new Acceptor(loop, listenAddr, true)), // 假设总是复用端口
      threadPool_(new EventLoopThreadPool(loop, name_)),
      businessThreadPool_(nullptr),  // 延迟初始化
      ssl_(ssl),
      started_(0),
      nextConnId_(1)
{

    // 如果启用 SSL，则初始化 SSL 上下文
    if (ssl_)
    {
        sslContext_ = std::make_unique<SslContext>();
        // 假设证书和私钥文件在程序运行的根目录下
        sslContext_->loadCertificate("server.crt", "server.key");
    }

    acceptor_->setNewConnectionCallback(std::bind(&TcpServer::newConnection, this,
                                                  std::placeholders::_1, std::placeholders::_2));
}

TcpServer::~TcpServer()
{
    for (auto &item : connections_)
    {
        std::shared_ptr<TcpConnection> conn(item.second);
        item.second.reset();
        conn->getLoop()->runInLoop(std::bind(&TcpConnection::connectDestroyed, conn));
    }
}

void TcpServer::setThreadNum(int numThreads)
{
    threadPool_->setThreadNum(numThreads);
}

void TcpServer::setBusinessThreadNum(int numThreads)
{
    if (numThreads > 0) {
        businessThreadPool_ = std::make_unique<ThreadPool>(numThreads);
        spdlog::info("TcpServer [{}] business thread pool initialized with {} threads", name_, numThreads);
    }
}

void TcpServer::executeBusinessAsync(const HttpRequest& req, HttpResponse* resp, AsyncBusinessCallback callback) {
    if (!businessThreadPool_) {
        // 如果没有业务线程池，直接在当前线程执行
        callback(req, resp, [](){});
        return;
    }
    
    // 提交到业务线程池执行
    auto task = [this, req, resp, callback]() {
        // 创建一个回调，在业务逻辑完成后回到IO线程
        auto ioCallback = [this, resp]() {
            // 这个回调将在IO线程中执行，可以安全地操作响应
            // 实际的响应发送已经在业务逻辑中完成
        };
        
        callback(req, resp, ioCallback);
    };
    
    businessThreadPool_->enqueue(task);
}

void TcpServer::start()
{
    if (started_++ == 0)
    {
        threadPool_->start(threadInitCallback_);
        loop_->runInLoop(std::bind(&Acceptor::listen, acceptor_.get()));
    }
}

// 这个函数在 baseLoop (mainLoop) 中执行
void TcpServer::newConnection(int sockfd, const InetAddress &peerAddr)
{
    EventLoop *ioLoop = threadPool_->getNextLoop();
    char buf[64] = {0};
    snprintf(buf, sizeof(buf), "-%s#%d", ipPort_.c_str(), nextConnId_);
    ++nextConnId_;
    std::string connName = name_ + buf;

    spdlog::info("TcpServer::newConnection [{}] - new connection [{}] from {}",
                 name_, connName, peerAddr.toIpPort());

    sockaddr_in local;
    bzero(&local, sizeof(local));
    socklen_t addrlen = sizeof(local);
    if (::getsockname(sockfd, (sockaddr *)&local, &addrlen) < 0)
    {
        spdlog::error("sockets::getLocalAddr");
    }
    InetAddress localAddr(local);

    // 【关键修复】根据是否启用 SSL，准备 SSL* 指针
    SSL *ssl = nullptr;
    if (ssl_)
    {
        ssl = SSL_new(sslContext_->get());
        SSL_set_fd(ssl, sockfd);
    }

    // 【关键修复】在调用构造函数时，传入第 6 个参数 ssl
    std::shared_ptr<TcpConnection> conn(new TcpConnection(ioLoop, connName, sockfd, localAddr, peerAddr, ssl));
    connections_[connName] = conn;

    conn->setConnectionCallback(connectionCallback_);
    conn->setHttpCallback(httpCallback_);
    conn->setWriteCompleteCallback(writeCompleteCallback_);
    conn->setCloseCallback(std::bind(&TcpServer::removeConnection, this, std::placeholders::_1));

    ioLoop->runInLoop(std::bind(&TcpConnection::connectEstablished, conn));
}

void TcpServer::removeConnection(const std::shared_ptr<TcpConnection> &conn)
{
    loop_->runInLoop(std::bind(&TcpServer::removeConnectionInLoop, this, conn));
}

void TcpServer::removeConnectionInLoop(const std::shared_ptr<TcpConnection> &conn)
{
    spdlog::info("TcpServer::removeConnectionInLoop [{}] - connection {}", name_, conn->name());
    connections_.erase(conn->name());
    EventLoop *ioLoop = conn->getLoop();
    ioLoop->queueInLoop(std::bind(&TcpConnection::connectDestroyed, conn));
}