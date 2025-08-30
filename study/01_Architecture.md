# 01. 架构设计与模块关系

本文档旨在分析项目的高层架构、识别核心模块，并阐明它们之间的依赖和通信关系。

## 1. 核心模块划分

通过分析代码库的目录结构和内容，可以将项目后端划分为以下几个核心模块：

*   **网络层 (`src/net`)**:
    这是项目的基础设施层，实现了一个基于 Reactor 模式（使用 `epoll`）的高性能事件驱动网络库。它封装了 TCP 通信、HTTP 协议解析/封装、WebSocket 协议处理等底层细节。该模块旨在提供稳定、高效的网络 I/O 能力。

*   **服务/业务逻辑层 (`src/base`)**:
    这是项目的核心，包含了所有的业务功能和应用服务。例如 `UserAuthService`（用户认证）、`ChatMessageService`（聊天逻辑）、`ImageProcessingService`（图像处理）等。此外，它还包括一些跨领域的服务，如 `DatabaseService`（数据库访问）、`CacheService`（缓存服务）和 `ServiceContainer`（服务容器，用于管理服务生命周期和依赖注入）。

*   **主程序入口 (`src/main.cpp`)**:
    这是应用的启动器。它的主要职责是：
    1.  初始化配置和日志系统。
    2.  创建并组装 `服务层` 和 `网络层`。
    3.  将 HTTP 路由、WebSocket处理器等注册到网络服务器。
    4.  启动服务器的事件循环，开始监听客户端请求。

## 2. 模块依赖与通信

模块间的依赖关系决定了系统的耦合度和可维护性。

*   **`服务层` -> `网络层` (强依赖)**:
    服务层是网络层的客户端。它使用网络层提供的接口来处理业务。例如，`SecurityMiddleware`（安全中间件）需要检查 `HttpRequest` 对象，而 `ChatWebSocketHandler` 则需要通过 `WebSocketManager` 来广播消息。这是一个标准的、自上而下的依赖关系。

*   **`网络层` -> `服务层` (弱依赖)**:
    理想情况下，底层网络库不应依赖上层业务。但在本项目中，存在一些微小的、出于实用性考虑的向上依赖：
    - `TcpConnection` 依赖 `base/TokenBucket.h` 来实现连接级别的速率限制。
    - `WebSocketMetricsHandler` 依赖 `base/CacheService.h` 和 `base/StructuredLogger.h` 来记录指标和日志。
    这种设计虽然牺牲了分层的绝对纯粹性，但它将一些高性能相关的逻辑（如限流）直接放在了数据路径上，是一种常见的性能优化权衡。

## 3. 高层次组件依赖图 (PlantUML)

以下是使用 PlantUML 描述的组件依赖关系图。您可以将其复制到支持 PlantUML 的工具（如 VSCode 插件、在线编辑器）中生成可视化图表。

```plantuml
@startuml
skinparam componentStyle uml2
title Project Architecture Diagram

package "Frontend" {
  [Web Browser (www)]
}

package "Backend Server" {
    component [main.cpp] as Main

    package "src" {
        component [Service Layer (base)] as Base
        component [Network Layer (net)] as Net
    }

    Main --> Base : Initializes
    Main --> Net : Configures & Starts

    Base ..> Net : Uses network classes (HTTPRequest, WebSocketManager, etc.)
    note right of Base : Strong, expected dependency

    Net ..> Base : Uses utilities (TokenBucket, Logger, etc.)
    note left of Net : Minor dependency for performance/utility reasons

}

package "External Services" {
  database "PostgreSQL"
  database "Redis"
  actor "OpenTelemetry Collector" as OTel
}


[Web Browser (www)] ..> Net : HTTP / WebSocket

Base ..> "PostgreSQL" : via libpqxx
Base ..> "Redis" : via redis++
Base ..> OTel : via opentelemetry-cpp

@enduml
```
