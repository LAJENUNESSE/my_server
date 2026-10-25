#pragma once

#include "WebSocketFrame.h"
#include <memory>
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <mutex>

class HttpRequest;
class HttpResponse;
class TcpConnection;

namespace net {

/**
 * @brief WebSocket连接状态
 */
enum class WebSocketState {
    CONNECTING,     // 连接中（握手阶段）
    OPEN,          // 已打开
    CLOSING,       // 关闭中
    CLOSED         // 已关闭
};

/**
 * @brief WebSocket消息类型
 */
enum class WebSocketMessageType {
    TEXT,          // 文本消息
    BINARY,        // 二进制消息
    PING,          // Ping消息
    PONG,          // Pong消息
    CLOSE          // 关闭消息
};

/**
 * @brief WebSocket消息
 */
struct WebSocketMessage {
    WebSocketMessageType type; // 消息类型
    std::vector<uint8_t> data; // 消息内容（文本或二进制数据，按type区分）
    
    WebSocketMessage(WebSocketMessageType t, const std::vector<uint8_t>& d)
        : type(t), data(d) {}
    
    WebSocketMessage(WebSocketMessageType t, const std::string& text)
        : type(t), data(text.begin(), text.end()) {}
    
    std::string asText() const {
        return std::string(data.begin(), data.end());
    }
};

// 前向声明
class WebSocketConnection;

/**
 * @brief WebSocket事件回调
 */
struct WebSocketCallbacks {
    using ConnectionPtr = std::shared_ptr<WebSocketConnection>;
    
    std::function<void(ConnectionPtr)> onOpen;
    std::function<void(ConnectionPtr, const WebSocketMessage&)> onMessage;
    std::function<void(ConnectionPtr, WebSocketCloseCode, const std::string&)> onClose;
    std::function<void(ConnectionPtr, const std::string&)> onError;
};

/**
 * @brief WebSocket连接类
 */
class WebSocketConnection : public std::enable_shared_from_this<WebSocketConnection> {
public:
    explicit WebSocketConnection(std::shared_ptr<TcpConnection> tcpConn);
    ~WebSocketConnection();

    /**
     * @brief 获取连接ID
     * @return 连接ID
     */
    const std::string& getId() const { return id_; }

    /**
     * @brief 获取连接状态
     * @return 当前状态
     */
    WebSocketState getState() const { return state_; }

    /**
     * @brief 发送文本消息
     * @param text 文本内容
     * @return 是否成功
     */
    bool sendText(const std::string& text);

    /**
     * @brief 发送二进制消息
     * @param data 二进制数据
     * @return 是否成功
     */
    bool sendBinary(const std::vector<uint8_t>& data);

    /**
     * @brief 发送Ping
     * @param data Ping数据
     * @return 是否成功
     */
    bool sendPing(const std::vector<uint8_t>& data = {});

    /**
     * @brief 发送Pong
     * @param data Pong数据
     * @return 是否成功
     */
    bool sendPong(const std::vector<uint8_t>& data = {});

    /**
     * @brief 关闭连接
     * @param code 关闭状态码
     * @param reason 关闭原因
     */
    void close(WebSocketCloseCode code = WebSocketCloseCode::NORMAL_CLOSURE, 
               const std::string& reason = "");

    /**
     * @brief 设置回调函数
     * @param callbacks 回调函数集合
     */
    void setCallbacks(const WebSocketCallbacks& callbacks) { callbacks_ = callbacks; }

    /**
     * @brief 处理接收到的数据
     * @param data 数据指针
     * @param length 数据长度
     */
    void handleData(const uint8_t* data, size_t length);

    /**
     * @brief 获取客户端地址
     * @return 客户端地址字符串
     */
    std::string getPeerAddress() const;

    /**
     * @brief 获取底层TCP连接
     * @return TCP连接指针
     */
    std::shared_ptr<TcpConnection> getTcpConnection() const { return tcpConnection_; }

    /**
     * @brief 设置用户数据
     * @param key 键
     * @param data 数据
     */
    void setUserData(const std::string& key, const std::string& data) {
        std::lock_guard<std::mutex> lock(userDataMutex_);
        userData_[key] = data;
    }

    /**
     * @brief 获取用户数据
     * @param key 键
     * @return 数据，如果不存在返回空字符串
     */
    std::string getUserData(const std::string& key) const {
        std::lock_guard<std::mutex> lock(userDataMutex_);
        auto it = userData_.find(key);
        return it != userData_.end() ? it->second : "";
    }

    /**
     * @brief 设置连接状态
     * @param state 新状态
     */
    void setState(WebSocketState state) { state_ = state; }

private:
    std::string id_;                                    // 连接ID
    std::shared_ptr<TcpConnection> tcpConnection_;     // 底层TCP连接
    WebSocketState state_;                             // 连接状态
    WebSocketFrameParser parser_;                      // 帧解析器
    WebSocketCallbacks callbacks_;                    // 回调函数
    std::unordered_map<std::string, std::string> userData_; // 用户自定义数据
    mutable std::mutex userDataMutex_;                // 用户数据锁
    // 分片消息重组状态（RFC 6455 §5.4）
    bool fragmenting_ = false;                         // 是否处于分片消息接收中
    WebSocketMessageType fragmentType_ = WebSocketMessageType::TEXT; // 首帧类型
    std::string fragmentBuffer_;                       // 已收到的分片载荷

    void processFrame(const WebSocketFrame& frame);
    void deliverMessage(WebSocketMessageType type, const std::string& payload);
    bool sendFrame(const std::vector<uint8_t>& frameData);
    void handleCloseFrame(const WebSocketFrame& frame);
    void handlePingFrame(const WebSocketFrame& frame);
    void handlePongFrame(const WebSocketFrame& frame);
    
    std::string generateConnectionId();
};

/**
 * @brief WebSocket连接管理器
 */
class WebSocketManager {
public:
    using ConnectionPtr = std::shared_ptr<WebSocketConnection>;

    WebSocketManager();
    ~WebSocketManager();

    /**
     * @brief 执行WebSocket握手
     * @param request HTTP请求
     * @param response HTTP响应
     * @param tcpConnection TCP连接
     * @return 握手是否成功
     */
    bool performHandshake(const HttpRequest& request, 
                         HttpResponse* response, 
                         std::shared_ptr<TcpConnection> tcpConnection);

    /**
     * @brief 添加连接
     * @param connection WebSocket连接
     */
    void addConnection(ConnectionPtr connection);

    /**
     * @brief 移除连接
     * @param connectionId 连接ID
     */
    void removeConnection(const std::string& connectionId);

    /**
     * @brief 获取连接
     * @param connectionId 连接ID
     * @return WebSocket连接，如果不存在返回nullptr
     */
    ConnectionPtr getConnection(const std::string& connectionId);

    /**
     * @brief 广播文本消息给所有连接
     * @param message 消息内容
     * @param excludeId 排除的连接ID（可选）
     */
    void broadcastText(const std::string& message, const std::string& excludeId = "");

    /**
     * @brief 广播二进制消息给所有连接
     * @param data 消息数据
     * @param excludeId 排除的连接ID（可选）
     */
    void broadcastBinary(const std::vector<uint8_t>& data, const std::string& excludeId = "");

    /**
     * @brief 广播WebSocket消息给所有连接
     * @param message WebSocket消息
     * @param excludeId 排除的连接ID（可选）
     */
    void broadcastMessage(const WebSocketMessage& message, const std::string& excludeId = "");

    /**
     * @brief 向指定房间广播消息
     * @param room 房间名称
     * @param message 消息内容
     * @param excludeId 排除的连接ID（可选）
     */
    void broadcastToRoom(const std::string& room, const std::string& message, const std::string& excludeId = "");

    /**
     * @brief 将连接加入房间
     * @param connectionId 连接ID
     * @param room 房间名称
     */
    void joinRoom(const std::string& connectionId, const std::string& room);

    /**
     * @brief 将连接移出房间
     * @param connectionId 连接ID
     * @param room 房间名称
     */
    void leaveRoom(const std::string& connectionId, const std::string& room);

    /**
     * @brief 获取活跃连接数
     * @return 连接数
     */
    size_t getConnectionCount() const;

    /**
     * @brief 获取房间中的连接数
     * @param room 房间名称
     * @return 连接数
     */
    size_t getRoomConnectionCount(const std::string& room) const;

    /**
     * @brief 设置默认回调函数
     * @param callbacks 回调函数集合
     */
    void setDefaultCallbacks(const WebSocketCallbacks& callbacks) { defaultCallbacks_ = callbacks; }

    /**
     * @brief 清理所有连接
     */
    void cleanup();

private:
    std::unordered_map<std::string, ConnectionPtr> connections_;          // 连接映射
    std::unordered_map<std::string, std::unordered_set<std::string>> rooms_; // 房间映射
    mutable std::mutex connectionsMutex_;                                // 连接锁
    mutable std::mutex roomsMutex_;                                      // 房间锁
    WebSocketCallbacks defaultCallbacks_;                               // 默认回调

    std::string calculateWebSocketAccept(const std::string& wsKey);
    bool validateWebSocketRequest(const HttpRequest& request);
};

} // namespace net
