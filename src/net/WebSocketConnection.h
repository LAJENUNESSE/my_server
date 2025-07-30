#pragma once

#include <memory>
#include <string>

class TcpConnection;

/**
 * WebSocket连接的抽象表示
 * 实际的WebSocket逻辑由WebSocketManager处理
 * 这个类主要用于类型安全和连接标识
 */
class WebSocketConnection
{
public:
    explicit WebSocketConnection(std::shared_ptr<TcpConnection> tcpConn, 
                                const std::string& id = "");
    ~WebSocketConnection();

    const std::string& getId() const { return id_; }
    std::shared_ptr<TcpConnection> getTcpConnection() const;
    
    // 禁用拷贝
    WebSocketConnection(const WebSocketConnection&) = delete;
    WebSocketConnection& operator=(const WebSocketConnection&) = delete;

private:
    std::string id_;
    std::weak_ptr<TcpConnection> tcpConnection_;
};
