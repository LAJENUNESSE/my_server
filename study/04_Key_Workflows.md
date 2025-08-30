# 04. 关键工作流程追踪

本文档旨在追踪一个核心的业务流程：**处理一个外部 HTTP GET 请求的完整生命周期**。这有助于理解系统中不同模块是如何协同工作，以及任务是如何在不同线程之间传递的。

## 一个 HTTP 请求的生命周期

我们将这个过程分解为四个主要阶段。

### 阶段 1: 连接建立 (主线程 / Main Loop)

此阶段由主 Reactor 线程（`main` 函数所在的线程）负责，其核心任务是接受连接并将其分发出去。

1.  **启动**: `main()` 函数初始化 `EventLoop` 和 `TcpServer`。`TcpServer` 在其构造函数中创建 `Acceptor` 对象。
2.  **监听**: `server.start()` 被调用，它通过 `loop_->runInLoop()` 在主线程上执行 `acceptor_->listen()`，开始监听端口。
3.  **接受连接**: 当一个客户端发起 TCP 连接时，主 `EventLoop` 感知到 `Acceptor` 的 `listen_fd` 变为可读状态。
4.  **分发连接**:
    *   `Acceptor::handleRead()` 被调用，它执行 `::accept()` 获得一个代表新客户端连接的文件描述符 `connfd`。
    *   `Acceptor` 随即调用它持有的 `NewConnectionCallback`，这个回调在 `main()` 中被绑定到了 `TcpServer::newConnection`。
    *   `TcpServer::newConnection` 从其管理的 `EventLoopThreadPool` 中轮询选择一个 I/O 线程（从 Reactor），并将 `connfd` 封装成一个 `TcpConnection` 对象。
    *   **【线程切换点】**: `TcpServer` 调用 `ioLoop->runInLoop()`，将 `TcpConnection::connectEstablished` 的执行任务派发到被选中的 I/O 线程。从此刻起，这个连接的生命周期完全由该 I/O 线程管理。

### 阶段 2: 请求接收与解析 (I/O 线程)

此阶段由被选中的 I/O 线程（从 Reactor）负责。

1.  **数据到达**: 客户端发送 HTTP 请求数据。I/O 线程的 `EventLoop` 检测到该连接的 `connfd` 变为可读。
2.  **读取数据**: `TcpConnection::handleRead()` 被调用。它从 `connfd` 读取数据，并存入该连接的输入缓冲区 `inputBuffer_`。
3.  **HTTP 解析**:
    *   `handleRead` 内部会调用 `HttpContext::parseRequest()` 来尝试解析 `inputBuffer_` 中的数据。
    *   `HttpContext` 是一个状态机，它持续解析直到一个完整的 HTTP 请求被成功识别，并封装成一个 `HttpRequest` 对象。
4.  **触发回调**:
    *   当 `HttpContext` 成功解析出一个请求后，它会调用它持有的 `onMessage` 回调，这个回调被 `TcpConnection` 设置为 `TcpConnection::onHttpMessage`。
    *   `TcpConnection::onHttpMessage` 接收到完整的 `HttpRequest` 对象，然后它会调用自身持有的 `httpCallback_`。这个回调，正是在 `main()` 函数中被设置的 `HttpRouter::route` 方法。

### 阶段 3: 路由与业务处理 (I/O 线程)

请求的派发和业务逻辑的执行仍然在同一个 I/O 线程中。

1.  **路由分发**: `HttpRouter::route()` 被调用。它根据 `HttpRequest` 对象的 `method()` 和 `path()`，在其内部的路由表（一个嵌套 `map`）中查找对应的处理器 `HttpCallback`。
2.  **中间件与业务逻辑**:
    *   在 `main.cpp` 的 `setupRoutes` 中，注册到路由表的处理器通常是被多个中间件（如 `HttpMetricsMiddleware`, `SecurityMiddleware`）层层包装的 `std::function`。
    *   这些中间件会依次执行（例如，记录指标、检查 JWT 令牌），最后调用最核心的业务逻辑处理器（一个 `lambda` 函数）。
    *   业务逻辑处理器执行具体任务，例如，它可能会通过 `ServiceContainer` 获取 `DatabaseService` 或 `CacheService` 的实例来查询数据。
3.  **构建响应**: 业务逻辑处理器创建一个 `HttpResponse` 对象，并填充状态码（`200 OK`）、头部（`Content-Type`）和响应体（`Body`）。

### 阶段 4: 响应发送 (I/O 线程)

响应的发送同样在此 I/O 线程中完成。

1.  **发送数据**: 业务逻辑执行完毕后，`HttpResponse` 对象被层层返回。最终，`TcpConnection::send()` 方法被调用。
2.  **写入网络**: `send()` 方法将 `HttpResponse` 对象序列化为标准的 HTTP 响应文本格式，并调用 `::write()` 将其写入 `connfd` 的内核发送缓冲区。
3.  **连接管理**: 根据 HTTP 协议（例如 `Connection: close` 头部），`TcpConnection` 决定是关闭连接还是保持其存活以接收下一个请求。

## 可视化序列图 (Mermaid)

```mermaid
sequenceDiagram
    participant Client
    participant MainThread as Main Loop<br>(Acceptor)
    participant IOThread as I/O Loop<br>(TcpConnection, HttpContext)
    participant Router as HttpRouter
    participant Handler as Business Logic<br>(+ Middleware)
    participant Services as ServiceContainer

    Client->>+MainThread: TCP Connect
    MainThread->>MainThread: Acceptor::handleRead()
    MainThread->>IOThread: newConnection(sockfd)
    Note over MainThread, IOThread: 线程切换点
    MainThread-->>-Client: TCP Handshake Complete

    Client->>+IOThread: HTTP Request data
    IOThread->>IOThread: TcpConnection::handleRead()
    IOThread->>IOThread: HttpContext::parseRequest()
    IOThread->>Router: httpCallback(req, resp)<br>[Calls HttpRouter::route]
    Router->>Handler: Dispatches to registered handler
    Handler->>Services: getService<T>()
    Services-->>Handler: Returns Service instance
    Handler->>Handler: Executes business logic
    Handler-->>Router: Populates HttpResponse object
    Router-->>IOThread: Returns control
    IOThread->>-Client: Writes HTTP Response data
```
