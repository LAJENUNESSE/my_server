#include "WebSocketManager.h"
#include "TcpConnection.h"
#include "HttpRequest.h"
#include "HttpResponse.h"
#include <openssl/sha.h>
#include <openssl/evp.h>
#include <spdlog/spdlog.h>
#include <random>
#include <iomanip>
#include <sstream>

namespace net {

// WebSocket GUID (RFC 6455)
static const std::string WS_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

// ===================== WebSocketConnection =====================

WebSocketConnection::WebSocketConnection(std::shared_ptr<TcpConnection> tcpConn)
    : tcpConnection_(tcpConn), state_(WebSocketState::CONNECTING) {
    id_ = generateConnectionId();
}

WebSocketConnection::~WebSocketConnection() {
    // 析构时不能调用 close()：close() 内部会 shared_from_this()，
    // 对正在析构的对象调用会抛 bad_weak_ptr。这里只同步发送 close 帧并关闭 TCP。
    if (tcpConnection_ && state_ != WebSocketState::CLOSED) {
        auto frameData = WebSocketFrameBuilder::buildCloseFrame(
            WebSocketCloseCode::GOING_AWAY, "Connection destroyed", false);
        std::string data(frameData.begin(), frameData.end());
        tcpConnection_->send(data);
        tcpConnection_->shutdown();
    }
}

bool WebSocketConnection::sendText(const std::string& text) {
    if (state_ != WebSocketState::OPEN) {
        return false;
    }

    auto frameData = WebSocketFrameBuilder::buildTextFrame(text, false);
    return sendFrame(frameData);
}

bool WebSocketConnection::sendBinary(const std::vector<uint8_t>& data) {
    if (state_ != WebSocketState::OPEN) {
        return false;
    }

    auto frameData = WebSocketFrameBuilder::buildBinaryFrame(data, false);
    return sendFrame(frameData);
}

bool WebSocketConnection::sendPing(const std::vector<uint8_t>& data) {
    if (state_ != WebSocketState::OPEN) {
        return false;
    }

    auto frameData = WebSocketFrameBuilder::buildPingFrame(data, false);
    return sendFrame(frameData);
}

bool WebSocketConnection::sendPong(const std::vector<uint8_t>& data) {
    if (state_ != WebSocketState::OPEN) {
        return false;
    }

    auto frameData = WebSocketFrameBuilder::buildPongFrame(data, false);
    return sendFrame(frameData);
}

void WebSocketConnection::close(WebSocketCloseCode code, const std::string& reason) {
    if (state_ == WebSocketState::CLOSED) {
        return;
    }

    setState(WebSocketState::CLOSING);
    
    auto frameData = WebSocketFrameBuilder::buildCloseFrame(code, reason, false);
    sendFrame(frameData);
    
    setState(WebSocketState::CLOSED);
    
    if (callbacks_.onClose) {
        callbacks_.onClose(shared_from_this(), code, reason);
    }
}

void WebSocketConnection::handleData(const uint8_t* data, size_t length) {
    int bytesProcessed = parser_.parseFrame(data, length);
    
    if (parser_.hasError()) {
        spdlog::error("WebSocket frame parsing error for connection {}", id_);
        close(WebSocketCloseCode::PROTOCOL_ERROR, "Frame parsing error");
        return;
    }
    
    if (parser_.isComplete()) {
        processFrame(parser_.getFrame());
        parser_.reset();
        
        // 如果还有剩余数据，递归处理
        if (static_cast<size_t>(bytesProcessed) < length) {
            handleData(data + bytesProcessed, length - bytesProcessed);
        }
    }
}

std::string WebSocketConnection::getPeerAddress() const {
    if (tcpConnection_) {
        return tcpConnection_->peerAddress().toIpPort();
    }
    return "unknown";
}

void WebSocketConnection::processFrame(const WebSocketFrame& frame) {
    switch (frame.opcode) {
        case WebSocketOpcode::TEXT:
        case WebSocketOpcode::BINARY: {
            WebSocketMessageType type = (frame.opcode == WebSocketOpcode::TEXT)
                                            ? WebSocketMessageType::TEXT
                                            : WebSocketMessageType::BINARY;
            if (fragmenting_) {
                // 分片消息未结束又收到新数据帧，违反 RFC 6455 §5.4
                close(WebSocketCloseCode::PROTOCOL_ERROR, "New data frame during fragmented message");
                break;
            }
            if (!frame.fin) {
                // 分片消息首帧：缓存，等待 CONTINUATION
                fragmenting_ = true;
                fragmentType_ = type;
                fragmentBuffer_.assign(frame.payload.begin(), frame.payload.end());
                break;
            }
            deliverMessage(type, std::string(frame.payload.begin(), frame.payload.end()));
            break;
        }
        case WebSocketOpcode::CONTINUATION: {
            if (!fragmenting_) {
                close(WebSocketCloseCode::PROTOCOL_ERROR, "CONTINUATION without fragmented message");
                break;
            }
            fragmentBuffer_.append(frame.payload.begin(), frame.payload.end());
            if (frame.fin) {
                fragmenting_ = false;
                deliverMessage(fragmentType_, std::move(fragmentBuffer_));
                fragmentBuffer_.clear();
            }
            break;
        }
        case WebSocketOpcode::CLOSE: {
            handleCloseFrame(frame);
            break;
        }
        case WebSocketOpcode::PING: {
            handlePingFrame(frame);
            break;
        }
        case WebSocketOpcode::PONG: {
            handlePongFrame(frame);
            break;
        }
        default: {
            spdlog::warn("Unsupported WebSocket opcode: {}", static_cast<int>(frame.opcode));
            close(WebSocketCloseCode::UNSUPPORTED_DATA, "Unsupported opcode");
            break;
        }
    }
}

void WebSocketConnection::deliverMessage(WebSocketMessageType type, const std::string& payload) {
    if (callbacks_.onMessage) {
        WebSocketMessage msg(type, payload);
        callbacks_.onMessage(shared_from_this(), msg);
    }
}

bool WebSocketConnection::sendFrame(const std::vector<uint8_t>& frameData) {
    if (!tcpConnection_ || !tcpConnection_->connected()) {
        return false;
    }

    std::string data(frameData.begin(), frameData.end());
    tcpConnection_->send(data);
    return true;
}

void WebSocketConnection::handleCloseFrame(const WebSocketFrame& frame) {
    WebSocketCloseCode code = WebSocketCloseCode::NORMAL_CLOSURE;
    std::string reason;

    if (frame.payload.size() >= 2) {
        uint16_t codeValue = (static_cast<uint16_t>(frame.payload[0]) << 8) |
                            static_cast<uint16_t>(frame.payload[1]);
        code = static_cast<WebSocketCloseCode>(codeValue);

        if (frame.payload.size() > 2) {
            reason = std::string(frame.payload.begin() + 2, frame.payload.end());
        }
    }

    // RFC 6455 §5.5.1：收到 close 帧后必须回送 close 帧并关闭底层 TCP
    if (state_ != WebSocketState::CLOSED) {
        auto frameData = WebSocketFrameBuilder::buildCloseFrame(code, reason, false);
        sendFrame(frameData);
    }
    setState(WebSocketState::CLOSED);

    if (tcpConnection_) {
        tcpConnection_->shutdown();
    }

    if (callbacks_.onClose) {
        callbacks_.onClose(shared_from_this(), code, reason);
    }
}

void WebSocketConnection::handlePingFrame(const WebSocketFrame& frame) {
    // 回复Pong
    sendPong(frame.payload);
    
    if (callbacks_.onMessage) {
        WebSocketMessage msg(WebSocketMessageType::PING, frame.payload);
        callbacks_.onMessage(shared_from_this(), msg);
    }
}

void WebSocketConnection::handlePongFrame(const WebSocketFrame& frame) {
    if (callbacks_.onMessage) {
        WebSocketMessage msg(WebSocketMessageType::PONG, frame.payload);
        callbacks_.onMessage(shared_from_this(), msg);
    }
}

std::string WebSocketConnection::generateConnectionId() {
    static std::random_device rd;
    static std::mt19937 gen(rd());
    static std::uniform_int_distribution<uint64_t> dis;
    
    std::stringstream ss;
    ss << "ws_" << std::hex << dis(gen);
    return ss.str();
}

// ===================== WebSocketManager =====================

WebSocketManager::WebSocketManager() {
}

WebSocketManager::~WebSocketManager() {
    cleanup();
}

bool WebSocketManager::performHandshake(const HttpRequest& request, 
                                       HttpResponse* response, 
                                       std::shared_ptr<TcpConnection> tcpConnection) {
    // 验证WebSocket请求
    if (!validateWebSocketRequest(request)) {
        std::string peerAddr = tcpConnection ? tcpConnection->peerAddress().toIpPort() : "unknown";
        spdlog::warn("Invalid WebSocket handshake request from {}", peerAddr);
        response->setStatusCode(HttpResponse::k400BadRequest);
        response->setBody("Invalid WebSocket request");
        return false;
    }

    // 获取WebSocket-Key
    std::string wsKey = request.getHeader("Sec-WebSocket-Key");
    if (wsKey.empty()) {
        response->setStatusCode(HttpResponse::k400BadRequest);
        response->setBody("Missing Sec-WebSocket-Key");
        return false;
    }

    // 计算WebSocket-Accept
    std::string wsAccept = calculateWebSocketAccept(wsKey);

    // 设置响应头
    response->setStatusCode(HttpResponse::k101SwitchingProtocols);
    response->setStatusMessage("Switching Protocols");
    response->addHeader("Upgrade", "websocket");
    response->addHeader("Connection", "Upgrade");
    response->addHeader("Sec-WebSocket-Accept", wsAccept);

    // 创建WebSocket连接
    auto wsConnection = std::make_shared<WebSocketConnection>(tcpConnection);
    wsConnection->setCallbacks(defaultCallbacks_);
    wsConnection->setState(WebSocketState::OPEN);

    // 升级TCP连接为WebSocket模式 - 关键修复！
    if (tcpConnection) {
        tcpConnection->upgradeToWebSocket(wsConnection);
    }

    // 添加到管理器
    addConnection(wsConnection);

    spdlog::info("WebSocket handshake successful for connection {}", wsConnection->getId());

    // 只有当tcpConnection有效时才记录对等地址
    if (tcpConnection) {
        spdlog::debug("WebSocket connection from {}", tcpConnection->peerAddress().toIpPort());
    }

    // 触发连接回调
    if (defaultCallbacks_.onOpen) {
        defaultCallbacks_.onOpen(wsConnection);
    }

    return true;
}

void WebSocketManager::addConnection(ConnectionPtr connection) {
    std::lock_guard<std::mutex> lock(connectionsMutex_);
    connections_[connection->getId()] = connection;
    
    spdlog::info("Added WebSocket connection {}, total connections: {}", 
                connection->getId(), connections_.size());
}

void WebSocketManager::removeConnection(const std::string& connectionId) {
    std::lock_guard<std::mutex> lock(connectionsMutex_);
    auto it = connections_.find(connectionId);
    if (it != connections_.end()) {
        connections_.erase(it);
        
        spdlog::info("Removed WebSocket connection {}, remaining connections: {}", 
                    connectionId, connections_.size());
    }

    // 从所有房间中移除
    std::lock_guard<std::mutex> roomLock(roomsMutex_);
    for (auto& [room, connectionIds] : rooms_) {
        connectionIds.erase(connectionId);
    }
}

WebSocketManager::ConnectionPtr WebSocketManager::getConnection(const std::string& connectionId) {
    std::lock_guard<std::mutex> lock(connectionsMutex_);
    auto it = connections_.find(connectionId);
    return it != connections_.end() ? it->second : nullptr;
}

void WebSocketManager::broadcastText(const std::string& message, const std::string& excludeId) {
    std::lock_guard<std::mutex> lock(connectionsMutex_);
    
    for (const auto& [id, connection] : connections_) {
        if (id != excludeId && connection->getState() == WebSocketState::OPEN) {
            connection->sendText(message);
        }
    }
}

void WebSocketManager::broadcastBinary(const std::vector<uint8_t>& data, const std::string& excludeId) {
    std::lock_guard<std::mutex> lock(connectionsMutex_);
    
    for (const auto& [id, connection] : connections_) {
        if (id != excludeId && connection->getState() == WebSocketState::OPEN) {
            connection->sendBinary(data);
        }
    }
}

void WebSocketManager::broadcastMessage(const WebSocketMessage& message, const std::string& excludeId) {
    std::lock_guard<std::mutex> lock(connectionsMutex_);
    
    for (const auto& [id, connection] : connections_) {
        if (id != excludeId && connection->getState() == WebSocketState::OPEN) {
            switch (message.type) {
                case WebSocketMessageType::TEXT:
                    {
                        std::string text(message.data.begin(), message.data.end());
                        connection->sendText(text);
                    }
                    break;
                case WebSocketMessageType::BINARY:
                    connection->sendBinary(message.data);
                    break;
                case WebSocketMessageType::PING:
                    connection->sendPing(message.data);
                    break;
                case WebSocketMessageType::PONG:
                    connection->sendPong(message.data);
                    break;
                default:
                    // CLOSE类型不适合广播
                    break;
            }
        }
    }
}

void WebSocketManager::broadcastToRoom(const std::string& room, const std::string& message, const std::string& excludeId) {
    std::unordered_set<std::string> roomConnections;
    
    {
        std::lock_guard<std::mutex> roomLock(roomsMutex_);
        auto it = rooms_.find(room);
        if (it != rooms_.end()) {
            roomConnections = it->second;
        }
    }
    
    std::lock_guard<std::mutex> connLock(connectionsMutex_);
    for (const std::string& connectionId : roomConnections) {
        if (connectionId != excludeId) {
            auto it = connections_.find(connectionId);
            if (it != connections_.end() && it->second->getState() == WebSocketState::OPEN) {
                it->second->sendText(message);
            }
        }
    }
}

void WebSocketManager::joinRoom(const std::string& connectionId, const std::string& room) {
    std::lock_guard<std::mutex> lock(roomsMutex_);
    rooms_[room].insert(connectionId);
    
    spdlog::debug("Connection {} joined room {}", connectionId, room);
}

void WebSocketManager::leaveRoom(const std::string& connectionId, const std::string& room) {
    std::lock_guard<std::mutex> lock(roomsMutex_);
    auto it = rooms_.find(room);
    if (it != rooms_.end()) {
        it->second.erase(connectionId);
        if (it->second.empty()) {
            rooms_.erase(it);
        }
    }
    
    spdlog::debug("Connection {} left room {}", connectionId, room);
}

size_t WebSocketManager::getConnectionCount() const {
    std::lock_guard<std::mutex> lock(connectionsMutex_);
    return connections_.size();
}

size_t WebSocketManager::getRoomConnectionCount(const std::string& room) const {
    std::lock_guard<std::mutex> lock(roomsMutex_);
    auto it = rooms_.find(room);
    return it != rooms_.end() ? it->second.size() : 0;
}

void WebSocketManager::cleanup() {
    // Always lock connectionsMutex_ before roomsMutex_ to avoid deadlock
    std::lock_guard<std::mutex> connLock(connectionsMutex_);
    std::lock_guard<std::mutex> roomLock(roomsMutex_);
    
    // 关闭所有连接
    for (auto& [id, connection] : connections_) {
        connection->close(WebSocketCloseCode::GOING_AWAY, "Server shutdown");
    }
    
    connections_.clear();
    rooms_.clear();
    
    spdlog::info("WebSocket manager cleanup completed");
}

std::string WebSocketManager::calculateWebSocketAccept(const std::string& wsKey) {
    std::string combined = wsKey + WS_GUID;
    
    // 计算SHA1哈希
    unsigned char sha1Hash[SHA_DIGEST_LENGTH];
    SHA1(reinterpret_cast<const unsigned char*>(combined.c_str()), combined.length(), sha1Hash);
    
    // Base64编码
    BIO* bio = BIO_new(BIO_s_mem());
    BIO* b64 = BIO_new(BIO_f_base64());
    bio = BIO_push(b64, bio);
    
    BIO_set_flags(bio, BIO_FLAGS_BASE64_NO_NL);
    BIO_write(bio, sha1Hash, SHA_DIGEST_LENGTH);
    BIO_flush(bio);
    
    BUF_MEM* bufferPtr;
    BIO_get_mem_ptr(bio, &bufferPtr);
    
    std::string result(bufferPtr->data, bufferPtr->length);
    BIO_free_all(bio);
    
    return result;
}

bool WebSocketManager::validateWebSocketRequest(const HttpRequest& request) {
    // 检查请求方法
    if (request.method() != HttpRequest::kGet) {
        return false;
    }
    
    // 检查必需的头部
    std::string upgrade = request.getHeader("Upgrade");
    std::string connection = request.getHeader("Connection");
    std::string wsVersion = request.getHeader("Sec-WebSocket-Version");
    std::string wsKey = request.getHeader("Sec-WebSocket-Key");
    
    // 检查Upgrade头部
    std::transform(upgrade.begin(), upgrade.end(), upgrade.begin(), ::tolower);
    if (upgrade != "websocket") {
        return false;
    }
    
    // 检查Connection头部（可能包含多个值）
    std::transform(connection.begin(), connection.end(), connection.begin(), ::tolower);
    if (connection.find("upgrade") == std::string::npos) {
        return false;
    }
    
    // 检查WebSocket版本
    if (wsVersion != "13") {
        return false;
    }
    
    // 检查WebSocket-Key
    if (wsKey.empty()) {
        return false;
    }
    
    return true;
}

} // namespace net
