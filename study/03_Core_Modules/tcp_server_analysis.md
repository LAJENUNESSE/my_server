# 核心模块解析: TcpServer

**文件路径**: `src/net/TcpServer.cpp` 和 `src/net/TcpServer.h`

`TcpServer` 是整个网络库的门面和总指挥。理解它的设计和实现，是掌握此项目网络架构的关键。

## 1. 核心职责

`TcpServer` 的核心职责是 **管理 TCP 连接的生命周期**，并 **协调 I/O 线程**。它实现了经典的高性能服务器并发模型：**"one loop per thread"** (也常被称为主-从 Reactor 模式)。

具体来说，它负责：
1.  **监听端口**: 创建并管理一个 `Acceptor` 对象，用于在指定端口上监听新的客户端连接请求。
2.  **分发连接**: 当有新连接到达时，`Acceptor` 会通知 `TcpServer`。`TcpServer` 则从其内部的 `EventLoop` 线程池中，通过轮询（Round-Robin）策略选择一个 I/O 线程，并将这个新连接的后续所有 I/O 事件处理都交给该线程负责。
3.  **管理回调**: 它持有上层业务逻辑设置的回调函数（如 `HttpCallback`），并将它们传递给新创建的 `TcpConnection` 对象，从而将网络事件与业务处理逻辑解耦。
4.  **连接管理**: 维护一个所有活动连接的列表，并在连接关闭时，安全地从列表中移除并销毁连接对象。

## 2. 内存管理策略

`TcpServer` 的内存管理充分利用了现代 C++ 的 RAII (资源获取即初始化) 特性，以智能指针为主，确保了内存安全和自动资源回收。

*   **`std::unique_ptr`**: 用于独占拥有的成员。
    *   `acceptor_`: `TcpServer` 是 `Acceptor` 的唯一所有者。当 `TcpServer` 析构时，`acceptor_` 会被自动销毁。
    *   `sslContext_`: 如果启用了 SSL，`TcpServer` 会创建并独占 SSL 上下文。

*   **`std::shared_ptr`**: 用于共享生命周期的对象，这是该模块内存管理的核心。
    *   `TcpConnection`: **连接对象 `TcpConnection` 的生命周期由 `std::shared_ptr` 管理**。当一个新连接建立时，会创建一个 `shared_ptr<TcpConnection>`。这个智能指针至少有两处被持有：
        1.  在 `TcpServer` 的 `connections_` 成员 (一个 `map`) 中。
        2.  在传递给 I/O 线程 `EventLoop` 的回调函数中（例如 `connectEstablished`、`setCloseCallback` 等的 `std::bind` 对象）。
    *   这种共享所有权机制确保了即使 `TcpServer` 想销毁连接（例如，服务器关闭时），只要 I/O 线程中仍有未完成的事件回调，连接对象就不会被提前销毁，反之亦然。只有当所有指向该连接的 `shared_ptr` 都被释放后，连接对象才会被安全地析构。

## 3. 并发处理策略

`TcpServer` 的并发模型是其设计的精髓，它完全避免了使用显式的互斥锁（`std::mutex`），而是通过 **线程间消息传递** 来保证线程安全。

*   **模型**: "主 Reactor + 从 Reactor" 模型。
    *   **主 Reactor (Main Loop)**: `TcpServer` 对象本身所属的 `EventLoop` (`loop_`)。它只负责一项任务：监听和接受新连接。
    *   **从 Reactor (I/O Loops)**: `EventLoopThreadPool` (`threadPool_`) 管理的线程池。池中的每个线程都运行着自己的 `EventLoop`。它们负责处理所有已连接客户端的读写事件。

*   **线程安全机制**:
    *   **线程约束 (Thread Confinement)**: 每个 `TcpConnection` 的所有操作都被严格限制在其被分配到的 I/O 线程中完成。其他线程（包括主线程）不能直接操作它。
    *   **跨线程通信**: 如果一个线程（如主线程）需要对另一个线程（如某个 I/O 线程）拥有的对象进行操作，它不会直接调用，而是将一个函数（`std::function`）打包，通过 `EventLoop::runInLoop` 或 `EventLoop::queueInLoop` 方法投递到目标线程的事件队列中，由目标线程在未来的某个时间点安全地执行。
    *   **示例**: `removeConnection` 函数的实现就是最佳例子。当一个 I/O 线程检测到连接关闭时，它会调用 `TcpServer::removeConnection`。这个函数并不会直接修改属于主线程的 `connections_` 列表，而是将 `removeConnectionInLoop` 函数投递回主线程的 `EventLoop` 去执行，从而避免了对共享 `map` 的并发访问冲突。
    *   **原子操作**: `std::atomic_int started_` 用于确保 `start()` 方法只被执行一次，这是一个轻量级的、无锁的线程安全原语。

## 4. 关键函数逻辑逐行解释

`TcpServer::newConnection` 是整个服务的分发中枢，其逻辑最为关键。

```cpp
// 这个函数在 baseLoop (mainLoop) 中执行
void TcpServer::newConnection(int sockfd, const InetAddress &peerAddr)
{
    // 1. 从线程池中获取下一个 I/O EventLoop。这是实现负载均衡的核心。
    EventLoop *ioLoop = threadPool_->getNextLoop();

    // 2. 为新连接创建一个唯一的名称，便于日志和管理。
    char buf[64] = {0};
    snprintf(buf, sizeof(buf), "-%s#%d", ipPort_.c_str(), nextConnId_);
    ++nextConnId_;
    std::string connName = name_ + buf;

    spdlog::info("TcpServer::newConnection [{}] - new connection [{}] from {}",
                 name_, connName, peerAddr.toIpPort());

    // ... (获取本地地址的代码) ...

    // 3. (如果启用SSL) 从SSL上下文中为新连接创建一个SSL会话对象。
    SSL *ssl = nullptr;
    if (ssl_)
    {
        ssl = SSL_new(sslContext_->get());
        SSL_set_fd(ssl, sockfd);
    }

    // 4. 创建 TcpConnection 的智能指针。这是RAII的核心实践。
    //    注意，新连接的管理权从此刻起，逻辑上属于 ioLoop。
    std::shared_ptr<TcpConnection> conn(new TcpConnection(ioLoop, connName, sockfd, localAddr, peerAddr, ssl));

    // 5. 将新连接的 shared_ptr 存入服务器的连接 map 中，用于管理。
    connections_[connName] = conn;

    // 6. 将上层业务逻辑设置的回调函数，绑定到这个新连接上。
    conn->setConnectionCallback(connectionCallback_);
    conn->setHttpCallback(httpCallback_);
    conn->setWriteCompleteCallback(writeCompleteCallback_);

    // 7. 设置一个关闭回调，当连接断开时，会调用 TcpServer::removeConnection 来清理资源。
    conn->setCloseCallback(std::bind(&TcpServer::removeConnection, this, std::placeholders::_1));

    // 8. 【关键】将 connectEstablished 函数的执行任务，投递到被选中的 ioLoop 线程中。
    //     这会将连接的初始化（如注册epoll事件、执行连接回调）和后续所有I/O操作
    //     都转移到 ioLoop 所在的线程，实现了线程约束。
    ioLoop->runInLoop(std::bind(&TcpConnection::connectEstablished, conn));
}
```
