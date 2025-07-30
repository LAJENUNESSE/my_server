# WebSocket实时通信支持使用指南

## 概述

本项目已集成了RFC 6455标准的WebSocket实时通信支持，提供双向实时数据传输能力。WebSocket功能无缝集成在现有的HTTP服务器中，支持协议升级、房间管理、消息广播等企业级特性。

## 核心特性

### 🔌 协议支持
- **RFC 6455标准**: 完全符合WebSocket协议规范
- **帧类型支持**: TEXT、BINARY、PING、PONG、CLOSE帧
- **安全握手**: SHA1/Base64加密验证
- **掩码处理**: 自动处理客户端掩码数据

### 🏠 房间管理
- **房间分组**: 将连接分配到不同房间
- **定向广播**: 向特定房间广播消息
- **全局广播**: 向所有连接广播消息
- **连接追踪**: 自动管理连接生命周期

### 🔐 安全特性
- **SSL/TLS支持**: 支持wss://安全连接
- **状态验证**: 完整的连接状态机保护
- **错误处理**: 健壮的异常和错误处理

## 快速开始

### 1. 服务器端集成

#### 1.1 在main.cpp中设置WebSocket路由

```cpp
#include "net/WebSocketManager.h"

int main() {
    // ... 现有服务器初始化代码 ...
    
    // 创建WebSocket管理器
    auto wsManager = std::make_shared<net::WebSocketManager>();
    
    // 设置WebSocket处理路由
    server.setHttpCallback([wsManager](const HttpRequest& req, HttpResponse* resp) {
        // 检查是否为WebSocket升级请求
        if (req.path() == "/websocket" && wsManager->isWebSocketUpgradeRequest(req)) {
            // 执行WebSocket握手
            if (wsManager->performHandshake(req, resp, connection)) {
                // 握手成功，连接已升级为WebSocket
                return;
            }
        }
        
        // 其他HTTP请求处理...
        if (req.path() == "/") {
            resp->setStatusCode(HttpResponse::k200Ok);
            resp->setStatusMessage("OK");
            resp->setContentType("text/html");
            resp->setBody(loadWebSocketClientPage());
        }
    });
    
    // 启动服务器
    server.start();
    return 0;
}
```

#### 1.2 配置WebSocket回调函数

```cpp
// 设置WebSocket事件回调
net::WebSocketCallbacks callbacks;

// 连接建立回调
callbacks.onOpen = [](std::shared_ptr<net::WebSocketConnection> conn) {
    spdlog::info("WebSocket连接建立: {}", conn->getId());
    
    // 可以将连接加入特定房间
    // wsManager->joinRoom(conn->getId(), "general");
};

// 消息接收回调
callbacks.onMessage = [wsManager](std::shared_ptr<net::WebSocketConnection> conn, 
                                   const std::string& message) {
    spdlog::info("收到消息 [{}]: {}", conn->getId(), message);
    
    // 解析消息并路由处理
    try {
        auto json = nlohmann::json::parse(message);
        std::string type = json["type"];
        
        if (type == "join_room") {
            std::string room = json["room"];
            wsManager->joinRoom(conn->getId(), room);
            
            // 通知房间其他成员
            nlohmann::json notification;
            notification["type"] = "user_joined";
            notification["user"] = conn->getId();
            wsManager->broadcastToRoom(room, notification.dump());
            
        } else if (type == "chat_message") {
            std::string room = json["room"];
            std::string content = json["content"];
            
            // 广播聊天消息到房间
            nlohmann::json chatMsg;
            chatMsg["type"] = "chat_message";
            chatMsg["user"] = conn->getId();
            chatMsg["content"] = content;
            chatMsg["timestamp"] = std::time(nullptr);
            
            wsManager->broadcastToRoom(room, chatMsg.dump());
        }
        
    } catch (const std::exception& e) {
        spdlog::error("解析WebSocket消息失败: {}", e.what());
    }
};

// 连接关闭回调
callbacks.onClose = [wsManager](std::shared_ptr<net::WebSocketConnection> conn, 
                                 net::WebSocketCloseCode code, const std::string& reason) {
    spdlog::info("WebSocket连接关闭: {} - 代码: {}, 原因: {}", 
                 conn->getId(), static_cast<uint16_t>(code), reason);
    
    // 从所有房间移除连接
    wsManager->removeConnection(conn->getId());
};

// 错误回调
callbacks.onError = [](std::shared_ptr<net::WebSocketConnection> conn, const std::string& error) {
    spdlog::error("WebSocket错误 [{}]: {}", conn->getId(), error);
};

// 应用回调到管理器
wsManager->setDefaultCallbacks(callbacks);
```

### 2. 客户端连接示例

#### 2.1 JavaScript客户端

```javascript
// 建立WebSocket连接
const ws = new WebSocket('ws://localhost:9999/websocket');
// 或使用安全连接：const ws = new WebSocket('wss://localhost:9999/websocket');

// 连接建立
ws.onopen = function(event) {
    console.log('WebSocket连接已建立');
    
    // 加入房间
    const joinMessage = {
        type: 'join_room',
        room: 'general'
    };
    ws.send(JSON.stringify(joinMessage));
};

// 接收消息
ws.onmessage = function(event) {
    const data = JSON.parse(event.data);
    console.log('收到消息:', data);
    
    if (data.type === 'chat_message') {
        displayChatMessage(data.user, data.content, data.timestamp);
    } else if (data.type === 'user_joined') {
        displayUserJoined(data.user);
    }
};

// 发送聊天消息
function sendChatMessage(content) {
    const message = {
        type: 'chat_message',
        room: 'general',
        content: content
    };
    ws.send(JSON.stringify(message));
}

// 连接关闭
ws.onclose = function(event) {
    console.log('WebSocket连接已关闭:', event.code, event.reason);
};

// 错误处理
ws.onerror = function(error) {
    console.error('WebSocket错误:', error);
};
```

#### 2.2 HTML客户端页面示例

```html
<!DOCTYPE html>
<html>
<head>
    <title>WebSocket聊天室</title>
    <style>
        #messages { height: 400px; overflow-y: scroll; border: 1px solid #ccc; padding: 10px; }
        #input { width: 80%; }
        #send { width: 15%; }
    </style>
</head>
<body>
    <h1>WebSocket实时聊天室</h1>
    
    <div id="messages"></div>
    <br>
    <input type="text" id="input" placeholder="输入消息..." onkeypress="handleKeyPress(event)">
    <button id="send" onclick="sendMessage()">发送</button>
    
    <script>
        const ws = new WebSocket('ws://localhost:9999/websocket');
        const messages = document.getElementById('messages');
        const input = document.getElementById('input');
        
        ws.onopen = function() {
            addMessage('系统', '连接已建立');
            // 自动加入默认房间
            ws.send(JSON.stringify({type: 'join_room', room: 'general'}));
        };
        
        ws.onmessage = function(event) {
            const data = JSON.parse(event.data);
            if (data.type === 'chat_message') {
                addMessage(data.user, data.content);
            } else if (data.type === 'user_joined') {
                addMessage('系统', data.user + ' 加入了房间');
            }
        };
        
        ws.onclose = function(event) {
            addMessage('系统', '连接已断开');
        };
        
        function sendMessage() {
            const content = input.value.trim();
            if (content) {
                ws.send(JSON.stringify({
                    type: 'chat_message',
                    room: 'general',
                    content: content
                }));
                input.value = '';
            }
        }
        
        function handleKeyPress(event) {
            if (event.key === 'Enter') {
                sendMessage();
            }
        }
        
        function addMessage(user, content) {
            const timestamp = new Date().toLocaleTimeString();
            messages.innerHTML += `<div><strong>[${timestamp}] ${user}:</strong> ${content}</div>`;
            messages.scrollTop = messages.scrollHeight;
        }
    </script>
</body>
</html>
```

## 高级功能

### 3. 房间管理

```cpp
// 创建和管理房间
auto wsManager = std::make_shared<net::WebSocketManager>();

// 用户加入房间
wsManager->joinRoom("user123", "chat_room_1");
wsManager->joinRoom("user456", "chat_room_1");
wsManager->joinRoom("user789", "chat_room_2");

// 向特定房间广播消息
std::string roomMessage = R"({"type":"notification","content":"欢迎来到聊天室1！"})";
wsManager->broadcastToRoom("chat_room_1", roomMessage);

// 向所有连接广播消息
std::string globalMessage = R"({"type":"system","content":"服务器将在5分钟后重启"})";
wsManager->broadcastText(globalMessage);

// 用户离开房间
wsManager->leaveRoom("user123", "chat_room_1");

// 获取房间用户列表
auto users = wsManager->getRoomUsers("chat_room_1");
for (const auto& userId : users) {
    spdlog::info("房间用户: {}", userId);
}
```

### 4. 自定义消息类型处理

```cpp
// 定义消息处理器
class WebSocketMessageHandler {
public:
    static void handleMessage(std::shared_ptr<net::WebSocketConnection> conn,
                            const std::string& message,
                            std::shared_ptr<net::WebSocketManager> wsManager) {
        try {
            auto json = nlohmann::json::parse(message);
            std::string type = json["type"];
            
            if (type == "heartbeat") {
                handleHeartbeat(conn);
            } else if (type == "file_share") {
                handleFileShare(conn, json, wsManager);
            } else if (type == "voice_call") {
                handleVoiceCall(conn, json, wsManager);
            } else if (type == "screen_share") {
                handleScreenShare(conn, json, wsManager);
            }
            
        } catch (const std::exception& e) {
            spdlog::error("消息处理失败: {}", e.what());
            
            // 发送错误响应
            nlohmann::json errorResponse;
            errorResponse["type"] = "error";
            errorResponse["message"] = "消息格式错误";
            conn->sendText(errorResponse.dump());
        }
    }
    
private:
    static void handleHeartbeat(std::shared_ptr<net::WebSocketConnection> conn) {
        // 响应心跳
        nlohmann::json pong;
        pong["type"] = "pong";
        pong["timestamp"] = std::time(nullptr);
        conn->sendText(pong.dump());
    }
    
    static void handleFileShare(std::shared_ptr<net::WebSocketConnection> conn,
                              const nlohmann::json& data,
                              std::shared_ptr<net::WebSocketManager> wsManager) {
        std::string filename = data["filename"];
        std::string room = data["room"];
        
        // 广播文件分享通知
        nlohmann::json shareNotification;
        shareNotification["type"] = "file_shared";
        shareNotification["user"] = conn->getId();
        shareNotification["filename"] = filename;
        shareNotification["timestamp"] = std::time(nullptr);
        
        wsManager->broadcastToRoom(room, shareNotification.dump());
    }
};
```

### 5. 性能监控和指标

```cpp
// 集成性能监控
class WebSocketMetrics {
public:
    static void recordConnection(const std::string& connectionId) {
        activeConnections_++;
        totalConnections_++;
        spdlog::info("WebSocket连接统计 - 活跃: {}, 总计: {}", 
                     activeConnections_, totalConnections_);
    }
    
    static void recordDisconnection(const std::string& connectionId) {
        activeConnections_--;
        spdlog::info("WebSocket连接断开 - 当前活跃连接: {}", activeConnections_);
    }
    
    static void recordMessage(size_t messageSize) {
        messagesProcessed_++;
        totalBytesProcessed_ += messageSize;
        
        if (messagesProcessed_ % 100 == 0) {
            spdlog::info("WebSocket消息统计 - 处理数: {}, 总字节数: {}", 
                         messagesProcessed_, totalBytesProcessed_);
        }
    }
    
    static nlohmann::json getMetrics() {
        nlohmann::json metrics;
        metrics["active_connections"] = activeConnections_;
        metrics["total_connections"] = totalConnections_;
        metrics["messages_processed"] = messagesProcessed_;
        metrics["total_bytes_processed"] = totalBytesProcessed_;
        return metrics;
    }
    
private:
    static std::atomic<int> activeConnections_;
    static std::atomic<int> totalConnections_;
    static std::atomic<long long> messagesProcessed_;
    static std::atomic<long long> totalBytesProcessed_;
};
```

## 配置选项

### 6. server.json配置示例

```json
{
    "server": {
        "port": 9999,
        "ssl_enabled": true,
        "ssl_cert_file": "server.crt",
        "ssl_key_file": "server.key"
    },
    "websocket": {
        "max_connections": 1000,
        "max_message_size": 65536,
        "heartbeat_interval": 30,
        "idle_timeout": 300,
        "compression_enabled": true,
        "rooms": {
            "max_rooms": 100,
            "max_users_per_room": 50
        }
    },
    "logging": {
        "level": "info",
        "websocket_debug": false
    }
}
```

## 故障排除

### 常见问题

1. **连接无法建立**
   - 检查服务器是否正确监听WebSocket路径
   - 验证握手请求头是否正确
   - 确认防火墙设置

2. **消息丢失**
   - 检查缓冲区大小配置
   - 验证网络连接稳定性
   - 确认消息格式正确

3. **性能问题**
   - 监控活跃连接数量
   - 检查消息处理延迟
   - 考虑启用压缩

### 调试日志

```cpp
// 启用WebSocket调试日志
spdlog::set_level(spdlog::level::debug);

// 在WebSocket事件中添加详细日志
callbacks.onMessage = [](auto conn, const std::string& message) {
    spdlog::debug("WebSocket消息 [{}] 长度: {} 内容: {}", 
                  conn->getId(), message.length(), message.substr(0, 100));
};
```

## API参考

### WebSocketManager主要方法

- `isWebSocketUpgradeRequest(const HttpRequest&)` - 检查是否为升级请求
- `performHandshake(const HttpRequest&, HttpResponse*, TcpConnection*)` - 执行握手
- `broadcastText(const std::string&)` - 全局广播文本消息
- `broadcastToRoom(const std::string&, const std::string&)` - 房间广播
- `joinRoom(const std::string&, const std::string&)` - 加入房间
- `leaveRoom(const std::string&, const std::string&)` - 离开房间

### WebSocketConnection主要方法

- `sendText(const std::string&)` - 发送文本消息
- `sendBinary(const std::vector<uint8_t>&)` - 发送二进制消息
- `sendPing()` - 发送Ping帧
- `close(WebSocketCloseCode, const std::string&)` - 关闭连接

通过以上配置和示例，您的项目现在具备了完整的WebSocket实时通信能力，可以支持聊天室、实时通知、协作应用等各种实时交互场景。
