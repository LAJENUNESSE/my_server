#include "WebSocketConnection.h"
#include "TcpConnection.h"
#include "spdlog/spdlog.h"
#include <uuid/uuid.h>

WebSocketConnection::WebSocketConnection(std::shared_ptr<TcpConnection> tcpConn, 
                                        const std::string& id)
    : tcpConnection_(tcpConn)
{
    if (id.empty())
    {
        // 生成唯一ID
        uuid_t uuid;
        uuid_generate(uuid);
        char uuid_str[37];
        uuid_unparse(uuid, uuid_str);
        id_ = std::string(uuid_str);
    }
    else
    {
        id_ = id;
    }
    
    spdlog::info("WebSocketConnection created with id: {}", id_);
}

WebSocketConnection::~WebSocketConnection()
{
    spdlog::info("WebSocketConnection destroyed with id: {}", id_);
}

std::shared_ptr<TcpConnection> WebSocketConnection::getTcpConnection() const
{
    return tcpConnection_.lock();
}
