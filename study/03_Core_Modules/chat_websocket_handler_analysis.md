# 核心模块解析: ChatWebSocketHandler

**文件路径**: `src/base/ChatWebSocketHandler.cpp` 和 `src/base/ChatWebSocketHandler.h`

`ChatWebSocketHandler` 是一个典型的业务逻辑处理器，它完美地展示了如何在上层利用 `net` 模块提供的网络能力，并结合 `base` 模块中的其他服务，来实现一个完整的、有状态的功能（实时聊天）。

## 1. 核心职责

`ChatWebSocketHandler` 的核心职责是 **管理所有与聊天功能相关的 WebSocket 会话**，并将协议消息转化为具体的业务操作。

1.  **会话状态管理**: 它是所有在线聊天用户的状态中心。它维护着从 `userId` 到具体 WebSocket 连接的映射，并跟踪每个用户的心跳和在线状态。
2.  **协议解析与分发**: 它定义了一套基于 JSON 的简单应用层协议（通过 `action` 字段区分）。当收到 WebSocket 消息时，它负责解析消息，并根据 `action` 将其分发给不同的处理函数，如 `handleUserAuth`（用户认证）、`handleChatMessage`（处理聊天消息）或 `handleHeartbeat`（处理心跳）。
3.  **业务逻辑编排**: 它作为业务的“编排者”，负责调用其他更具体的服务。例如，在 `handleUserAuth` 中，它（理论上）会调用 `UserAuthService` 来验证令牌；在 `handleChatMessage` 中，它会调用 `ChatMessageService` 来存储消息，然后调用 `sendMessageToUser` 来派发消息。
4.  **连接生命周期管理**: 它通过向底层的 `WebSocketManager` 注册回调函数（`onOpen`, `onMessage`, `onClose`），接管了从连接建立、消息处理到连接关闭的整个生命周期。

## 2. 内存管理策略

`ChatWebSocketHandler` 的内存管理清晰地划分了不同对象的职责和所有权。

*   **`std::shared_ptr<net::WebSocketConnection>`**: 它从网络层接收并持有连接对象的 `shared_ptr`。这表明它参与了网络连接对象的生命周期共享，但并不独占它。
*   **`std::unique_ptr<ChatUserConnection>`**: 这是其内存管理的一个关键设计点。它将包含用户ID、连接指针、心跳时间等信息的 `ChatUserConnection` 结构体封装在 `unique_ptr` 中。这表示 `ChatWebSocketHandler` **独占**了“聊天用户会话”这个概念的所有权。当一个用户从 `userConnections_` map 中被移除时，对应的 `unique_ptr` 会被销毁，从而自动释放 `ChatUserConnection` 结构体占用的内存。

这种 `shared_ptr` (用于网络资源) 和 `unique_ptr` (用于业务状态) 的组合，是一种权责分明、安全高效的内存管理模式。

## 3. 并发处理策略

`ChatWebSocketHandler` 的并发模型与 `TcpServer` 的无锁消息传递模型截然不同，它采用了更传统但非常实用的 **基于互斥锁（Mutex）的同步机制**。

*   **模型**: **线程安全共享状态 (Thread-Safe Shared State)**。`ChatWebSocketHandler` 本身是一个被多个 I/O 线程并发访问的共享对象。为了保护其内部状态（主要是 `userConnections_` 和 `connectionToUser_` 这两个 map），它使用了一个 **`std::mutex` (`connectionsMutex_`)**。

*   **线程安全机制**:
    *   **临界区 (Critical Section)**: 几乎所有需要访问或修改内部 `map` 的公共方法和回调函数，都在函数体的最开始处使用 `std::lock_guard<std::mutex> lock(connectionsMutex_);` 来获取锁。这创建了一个临界区，确保了在任何时刻，只有一个线程能够操作这些共享数据，从而避免了数据竞争。
    *   **粗粒度锁定 (Coarse-Grained Locking)**: 该类使用一个全局的互斥锁来保护所有共享状态。这种方法的优点是实现简单、不易出错。缺点是在极高并发下，这个单一的锁可能会成为性能瓶颈，因为所有操作（如用户登录、发消息、用户离线）都会被串行化。对于大多数应用场景，这是一种完全可以接受的权衡。
    *   **专用心跳线程**: 它启动了一个独立的后台线程 (`heartbeatThread_`) 来周期性地检查和清理僵尸连接。这个线程在访问共享 `map` 时，也同样会获取 `connectionsMutex_`，从而确保了它的清理操作与正常的 I/O 线程操作是互斥的、安全的。

## 4. 关键函数逻辑逐行解释

`onMessageReceived` 是所有消息的入口，是理解其协议处理和分发逻辑的核心。

```cpp
void ChatWebSocketHandler::onMessageReceived(std::shared_ptr<net::WebSocketConnection> connection,
                                             const net::WebSocketMessage& message) {
    // 1. 协议假定只处理文本类型的 WebSocket 消息。
    if (message.type != net::WebSocketMessageType::TEXT) {
        // ... 记录日志并忽略非文本消息
        return;
    }

    try {
        // 2. 将收到的消息体解析为 nlohmann::json 对象。
        std::string messageText = message.asText();
        nlohmann::json messageJson = nlohmann::json::parse(messageText);

        // 3. 从 JSON 中提取 "action" 字段，这是协议分发的关键。
        std::string action = messageJson.value("action", "");

        // 4. 根据 "action" 的值，进行路由分发。
        if (action == "auth") {
            // 如果是认证请求，则调用认证处理器。
            handleUserAuth(connection, messageJson);

        } else if (action == "heartbeat") {
            // 如果是心跳，需要先找到是哪个用户发来的。
            // 这里需要加锁，因为要访问 connectionToUser_ map。
            std::lock_guard<std::mutex> lock(connectionsMutex_);
            auto it = connectionToUser_.find(connection->getId());
            if (it != connectionToUser_.end()) {
                handleHeartbeat(it->second); // 使用找到的 userId 处理心跳
            }

        } else if (action == "chat") {
            // 如果是聊天消息，同样需要先找到发送者。
            std::lock_guard<std::mutex> lock(connectionsMutex_);
            auto it = connectionToUser_.find(connection->getId());
            if (it != connectionToUser_.end()) {
                handleChatMessage(it->second, messageJson); // 使用找到的 userId 处理消息
            } else {
                // 如果在 map 中找不到，说明是一个未经认证的连接在尝试发消息，予以警告。
                LOG_WARN_JSON("Chat message from unauthenticated connection", {
                    {"connectionId", connection->getId()}
                });
            }
        }

    } catch (const std::exception& e) {
        // 5. 健壮性处理：如果 JSON 解析失败，捕获异常并记录错误，避免服务崩溃。
        LOG_ERROR_JSON("Failed to parse WebSocket message", {
            {"connectionId", connection->getId()},
            {"error", e.what()}
        });
    }
}
```
