#include "TcpConnection.h"
#include "spdlog/spdlog.h"
#include "EventLoop.h"
#include "Socket.h"
#include "Channel.h"
#include "base/Config.h"
#include "HttpResponse.h"
#include "WebSocketManager.h"
#include <errno.h>
#include <unistd.h>
#include <functional>
#include <openssl/err.h>

TcpConnection::TcpConnection(EventLoop *loop,
                             const std::string &name,
                             int sockfd,
                             const InetAddress &localAddr,
                             const InetAddress &peerAddr,
                             SSL *ssl)
    : loop_(loop),
      name_(name),
      state_(kConnecting),
      reading_(true),
      socket_(new Socket(sockfd)),
      channel_(new Channel(loop, sockfd)),
      localAddr_(localAddr),
      peerAddr_(peerAddr),
      ssl_(ssl, ::SSL_free),
      tokenBucket_(Config::instance().getRateLimitCapacity(),
                   Config::instance().getRateLimitRate())
{
    channel_->setReadCallback(std::bind(&TcpConnection::handleRead, this));
    channel_->setWriteCallback(std::bind(&TcpConnection::handleWrite, this));
    channel_->setCloseCallback(std::bind(&TcpConnection::handleClose, this));
    channel_->setErrorCallback(std::bind(&TcpConnection::handleError, this));

    spdlog::info("TcpConnection::ctor[{}] at fd={}", name_, sockfd);
    socket_->setKeepAlive(true);
}

TcpConnection::~TcpConnection()
{
    spdlog::info("TcpConnection::dtor[{}] at fd={}", name_, channel_->fd());
}

void TcpConnection::connectEstablished()
{
    if (ssl_)
    {
        setState(kHandshaking);
        // SSL 连接同样需要 tie，防止 TcpConnection 在 Channel 事件到达前被销毁导致 use-after-free
        channel_->tie(shared_from_this());
        handleHandshake();
    }
    else
    {
        setState(kConnected);
        channel_->tie(shared_from_this());
        channel_->enableReading();
        connectionCallback_(shared_from_this());
    }
}

void TcpConnection::handleHandshake()
{
    int ret = SSL_accept(ssl_.get());
    if (ret == 1)
    {
        setState(kConnected);
        channel_->setReadCallback(std::bind(&TcpConnection::handleRead, this));
        channel_->setWriteCallback(std::bind(&TcpConnection::handleWrite, this));
        if (channel_->isWriting())
        {
            channel_->disableWriting();
        }
        // 握手完成必须确保注册可读事件：ClientHello 常在 connectEstablished 前到达，
        // SSL_accept 立即成功时 events_ 仍为 0，不注册则连接永远收不到新事件
        channel_->enableReading();
        if (connectionCallback_)
        {
            connectionCallback_(shared_from_this());
        }
        handleRead();
    }
    else
    {
        int err = SSL_get_error(ssl_.get(), ret);
        if (err == SSL_ERROR_WANT_READ)
        {
            channel_->enableReading();
        }
        else if (err == SSL_ERROR_WANT_WRITE)
        {
            channel_->enableWriting();
        }
        else
        {
            spdlog::error("SSL_accept error: {}", ERR_reason_error_string(ERR_get_error()));
            handleClose();
        }
    }
}

void TcpConnection::handleRead()
{
    spdlog::info("TcpConnection::handleRead name:{} state:{}", name_, state_.load());
    
    if (state_ == kHandshaking)
    {
        handleHandshake();
        return;
    }

    if (state_ == kConnected)
    {
        readDataAndHandle([this]() {
            if (!context_.parseRequest(&inputBuffer_))
            {
                send("HTTP/1.1 400 Bad Request\r\n\r\n");
                shutdown();
            }
            if (context_.gotAll())
            {
                // 检查是否为WebSocket升级请求 - 在调用HTTP回调前处理
                const HttpRequest& request = context_.request();
                if (request.method() == HttpRequest::kGet &&
                    request.getHeader("Connection").find("Upgrade") != std::string::npos &&
                    request.getHeader("Upgrade") == "websocket" &&
                    request.path() == "/ws") {
                    
                    // 这是WebSocket升级请求，直接在TcpConnection层处理
                    spdlog::info("WebSocket upgrade request detected in TcpConnection {}", name_);
                    
                    // 如果有WebSocketManager，使用它执行升级
                    if (webSocketManager_) {
                        HttpResponse response(false); // WebSocket连接不关闭
                        
                        // 执行WebSocket握手升级
                        if (webSocketManager_->performHandshake(request, &response, shared_from_this())) {
                            spdlog::info("WebSocket upgrade successful for TcpConnection {}", name_);
                            
                            // 发送升级响应
                            Buffer buf;
                            response.appendToBuffer(&buf);
                            send(buf.retrieveAllAsString());
                            
                            // 重置HTTP上下文，因为现在是WebSocket连接
                            context_.reset();
                        } else {
                            spdlog::error("WebSocket upgrade failed for TcpConnection {}", name_);
                            send("HTTP/1.1 400 Bad Request\r\n\r\nWebSocket upgrade failed");
                            shutdown();
                        }
                    } else {
                        // 没有WebSocketManager，回退到原来的HTTP处理
                        spdlog::warn("WebSocket upgrade request but no WebSocketManager set");
                        HttpResponse response(true);
                        httpCallback_(request, &response);
                        
                        Buffer buf;
                        response.appendToBuffer(&buf);
                        send(buf.retrieveAllAsString());
                        
                        if (response.closeConnection()) {
                            shutdown();
                        }
                        context_.reset();
                    }
                } else {
                    // 普通HTTP请求处理
                    HttpResponse response(true); // 默认短连接
                    httpCallback_(context_.request(), &response);

                    Buffer buf;
                    response.appendToBuffer(&buf);
                    send(buf.retrieveAllAsString());

                    if (response.closeConnection())
                    {
                        shutdown();
                    }
                    context_.reset();
                }
            }
        });
    }
    else if (state_ == kWebSocket)
    {
        spdlog::info("TcpConnection::handleRead entering WebSocket branch for {}", name_);
        readDataAndHandle([this]() {
            spdlog::info("TcpConnection::handleRead WebSocket data handler called for {}", name_);
            if (wsDataCallback_)
            {
                spdlog::info("TcpConnection::handleRead calling wsDataCallback_ for {}", name_);
                wsDataCallback_(shared_from_this(), &inputBuffer_);
            } else {
                spdlog::error("TcpConnection::handleRead wsDataCallback_ is null for {}", name_);
            }
        });
    }
}

// Helper method to reduce code duplication in handleRead
void TcpConnection::readDataAndHandle(const std::function<void()> &dataHandler)
{
    int savedErrno = 0;
    ssize_t n = 0;
    if (ssl_)
    {
        char buf[65536];
        n = SSL_read(ssl_.get(), buf, sizeof(buf));
        if (n > 0)
        {
            inputBuffer_.append(buf, n);
        }
    }
    else
    {
        n = inputBuffer_.readFd(channel_->fd(), &savedErrno);
    }

    if (n > 0)
    {
        dataHandler();
    }
    else if (n == 0)
    {
        handleClose();
    }
    else
    {
        if (ssl_)
        {
            int err = SSL_get_error(ssl_.get(), n);
            if (err != SSL_ERROR_WANT_READ && err != SSL_ERROR_WANT_WRITE)
            {
                handleError();
            }
        }
        else
        {
            errno = savedErrno;
            spdlog::error("TcpConnection::handleRead error");
            handleError();
        }
    }
}

void TcpConnection::handleWrite()
{
    if (state_ == kHandshaking)
    {
        handleHandshake();
    }
    else if (state_ == kConnected || state_ == kWebSocket)
    {
        if (channel_->isWriting())
        {
            ssize_t n = 0;
            if (ssl_)
            {
                n = SSL_write(ssl_.get(), outputBuffer_.peek(), outputBuffer_.readableBytes());
            }
            else
            {
                n = ::write(channel_->fd(), outputBuffer_.peek(), outputBuffer_.readableBytes());
            }
            if (n > 0)
            {
                outputBuffer_.retrieve(n);
                if (outputBuffer_.readableBytes() == 0)
                {
                    channel_->disableWriting();
                    if (writeCompleteCallback_)
                    {
                        loop_->queueInLoop(std::bind(writeCompleteCallback_, shared_from_this()));
                    }
                    if (state_ == kDisconnecting)
                    {
                        shutdownInLoop();
                    }
                }
            }
            else
            {
                bool hardError = false;
                if (ssl_)
                {
                    int sslErr = SSL_get_error(ssl_.get(), static_cast<int>(n));
                    hardError = (sslErr != SSL_ERROR_WANT_WRITE && sslErr != SSL_ERROR_WANT_READ);
                }
                else
                {
                    hardError = (errno != EAGAIN && errno != EWOULDBLOCK);
                }

                if (hardError)
                {
                    // 写硬错误：停止 EPOLLOUT 轮询并关闭连接，避免水平触发下的忙循环
                    channel_->disableWriting();
                    spdlog::error("TcpConnection::handleWrite hard error, closing connection name:{}", name_);
                    handleClose();
                }
            }
        }
    }
}

void TcpConnection::send(const std::string &buf)
{
    // WebSocket 连接在握手完成后状态为 kWebSocket，其出站帧也走本路径
    if (state_ == kConnected || state_ == kWebSocket)
    {
        if (loop_->isInLoopThread())
        {
            sendInLoop(buf.c_str(), buf.size());
        }
        else
        {
            // 【关键修复】使用 lambda 捕获 string 的值，保证生命周期安全
            loop_->runInLoop([self = shared_from_this(), buf_copy = buf]()
                             { self->sendInLoop(buf_copy.c_str(), buf_copy.size()); });
        }
    }
}

void TcpConnection::sendInLoop(const void *data, size_t len)
{
    if (state_ == kDisconnected)
    {
        spdlog::warn("disconnected, give up writing");
        return;
    }
    ssize_t nwrote = 0;
    size_t remaining = len;

    if (!channel_->isWriting() && outputBuffer_.readableBytes() == 0)
    {
        if (ssl_)
        {
            nwrote = SSL_write(ssl_.get(), data, len);
        }
        else
        {
            nwrote = ::write(channel_->fd(), data, len);
        }
        if (nwrote >= 0)
        {
            remaining = len - nwrote;
            if (remaining == 0 && writeCompleteCallback_)
            {
                loop_->queueInLoop(std::bind(writeCompleteCallback_, shared_from_this()));
            }
        }
        else
        {
            bool hardError = false;
            if (ssl_)
            {
                // SSL_get_error 需要传入 SSL_write 的原始返回值
                int sslRet = static_cast<int>(nwrote);
                int sslErr = SSL_get_error(ssl_.get(), sslRet);
                hardError = (sslErr != SSL_ERROR_WANT_WRITE && sslErr != SSL_ERROR_WANT_READ);
            }
            else
            {
                hardError = (errno != EAGAIN && errno != EWOULDBLOCK);
            }

            nwrote = 0;
            if (hardError)
            {
                // 对端已关闭/连接复位等硬错误，继续缓冲重试只会忙循环
                spdlog::error("TcpConnection::sendInLoop hard error, closing connection name:{}", name_);
                handleClose();
                return;
            }
        }
    }

    if (remaining > 0)
    {
        outputBuffer_.append(static_cast<const char *>(data) + nwrote, remaining);
        if (!channel_->isWriting())
        {
            channel_->enableWriting();
        }
    }
}

void TcpConnection::handleError()
{
    int err = 0;
    if (ssl_)
    {
        err = ERR_get_error();
        char buf[256];
        ERR_error_string_n(err, buf, sizeof(buf));
        spdlog::error("TcpConnection::handleError name:{} - SSL_ERROR:{}", name_, buf);
    }
    else
    {
        // 【关键修复】补全 socket 错误处理
        int optval;
        socklen_t optlen = sizeof(optval);
        if (::getsockopt(channel_->fd(), SOL_SOCKET, SO_ERROR, &optval, &optlen) < 0)
        {
            err = errno;
        }
        else
        {
            err = optval;
        }
        spdlog::error("TcpConnection::handleError name:{} - SO_ERROR:{}", name_, err);
    }
}

// ===== 其他函数保持不变 =====
void TcpConnection::shutdown()
{
    if (state_ == kConnected || state_ == kWebSocket)
    {
        setState(kDisconnecting);
        loop_->runInLoop(std::bind(&TcpConnection::shutdownInLoop, shared_from_this()));
    }
}

void TcpConnection::shutdownInLoop()
{
    if (!channel_->isWriting())
    {
        socket_->shutdownWrite();
    }
}

void TcpConnection::connectDestroyed()
{
    if (state_ == kConnected || state_ == kWebSocket || state_ == kHandshaking)
    {
        setState(kDisconnected);
        channel_->disableAll();
        if (connectionCallback_)
            connectionCallback_(shared_from_this());
    }
    channel_->remove();
}

void TcpConnection::handleClose()
{
    setState(kDisconnected);
    channel_->disableAll();
    std::shared_ptr<TcpConnection> guardThis(shared_from_this());
    if (connectionCallback_)
        connectionCallback_(guardThis);
    if (closeCallback_)
        closeCallback_(guardThis);
}

void TcpConnection::upgradeToWebSocket(std::shared_ptr<net::WebSocketConnection> wsConn)
{
    spdlog::info("TcpConnection::upgradeToWebSocket name:{}", name_);
    setState(kWebSocket);
    wsConnection_ = wsConn;
    context_.reset(); // 清理HTTP上下文
    
    // 设置WebSocket数据回调，将数据转发给WebSocketConnection处理
    setWebSocketDataCallback([wsConn](const std::shared_ptr<TcpConnection>& tcpConn, Buffer* buffer) {
        if (wsConn && buffer->readableBytes() > 0) {
            std::string data = buffer->retrieveAllAsString();
            spdlog::info("TcpConnection forwarding {} bytes to WebSocketConnection", data.size());
            wsConn->handleData(reinterpret_cast<const uint8_t*>(data.data()), data.size());
        }
    });
    
    spdlog::info("TcpConnection::upgradeToWebSocket completed with data callback set");
}