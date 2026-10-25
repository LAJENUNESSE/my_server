#include "WebSocketFrame.h"
#include <random>
#include <algorithm>
#include <spdlog/spdlog.h>

namespace net {

// ===================== WebSocketFrameParser =====================

WebSocketFrameParser::WebSocketFrameParser() 
    : state_(ParseState::NEED_HEADER), bytesNeeded_(2), payloadReceived_(0) {
}

void WebSocketFrameParser::reset() {
    state_ = ParseState::NEED_HEADER;
    frame_ = WebSocketFrame();
    bytesNeeded_ = 2;
    payloadReceived_ = 0;
}

void WebSocketFrameParser::setState(ParseState state) {
    state_ = state;
}

int WebSocketFrameParser::parseFrame(const uint8_t* data, size_t length) {
    if (state_ == ParseState::ERROR || state_ == ParseState::COMPLETE) {
        return -1;
    }

    size_t totalConsumed = 0;
    
    while (totalConsumed < length && state_ != ParseState::COMPLETE && state_ != ParseState::ERROR) {
        size_t consumed = 0;
        bool success = false;

        switch (state_) {
            case ParseState::NEED_HEADER:
                success = parseHeader(data + totalConsumed, length - totalConsumed, consumed);
                break;
            case ParseState::NEED_PAYLOAD_LEN:
                success = parsePayloadLength(data + totalConsumed, length - totalConsumed, consumed);
                break;
            case ParseState::NEED_MASK_KEY:
                success = parseMaskingKey(data + totalConsumed, length - totalConsumed, consumed);
                break;
            case ParseState::NEED_PAYLOAD:
                success = parsePayload(data + totalConsumed, length - totalConsumed, consumed);
                break;
            default:
                setState(ParseState::ERROR);
                return -1;
        }

        if (!success) {
            setState(ParseState::ERROR);
            return -1;
        }

        if (consumed == 0) {
            // 成功返回但未消费任何字节：数据不足，等待更多数据
            break;
        }

        totalConsumed += consumed;
    }

    return static_cast<int>(totalConsumed);
}

bool WebSocketFrameParser::parseHeader(const uint8_t* data, size_t length, size_t& consumed) {
    consumed = 0;
    
    if (length < 2) {
        return true; // 需要更多数据
    }

    // 解析第一个字节：FIN + RSV + Opcode
    uint8_t firstByte = data[0];
    frame_.fin = (firstByte & 0x80) != 0;
    frame_.rsv1 = (firstByte & 0x40) != 0;
    frame_.rsv2 = (firstByte & 0x20) != 0;
    frame_.rsv3 = (firstByte & 0x10) != 0;
    frame_.opcode = static_cast<WebSocketOpcode>(firstByte & 0x0F);

    // 解析第二个字节：MASK + Payload length
    uint8_t secondByte = data[1];
    frame_.masked = (secondByte & 0x80) != 0;
    uint8_t payloadLen = secondByte & 0x7F;

    // RFC 6455 服务器端校验：未协商扩展时 RSV 必须为 0，客户端帧必须掩码
    if (frame_.rsv1 || frame_.rsv2 || frame_.rsv3 || !frame_.masked) {
        setState(ParseState::ERROR);
        return false;
    }

    WebSocketOpcode opcode = frame_.opcode;
    bool isControlFrame = (opcode == WebSocketOpcode::CLOSE ||
                           opcode == WebSocketOpcode::PING ||
                           opcode == WebSocketOpcode::PONG);
    // 控制帧载荷不得超过 125 字节，且不允许分片
    if (isControlFrame && (payloadLen > 125 || frame_.fin == 0)) {
        setState(ParseState::ERROR);
        return false;
    }

    consumed = 2;

    if (payloadLen < 126) {
        frame_.payloadLength = payloadLen;
        setState(frame_.masked ? ParseState::NEED_MASK_KEY : ParseState::NEED_PAYLOAD);
    } else if (payloadLen == 126) {
        setState(ParseState::NEED_PAYLOAD_LEN);
        bytesNeeded_ = 2;
    } else if (payloadLen == 127) {
        setState(ParseState::NEED_PAYLOAD_LEN);
        bytesNeeded_ = 8;
    }

    return true;
}

bool WebSocketFrameParser::parsePayloadLength(const uint8_t* data, size_t length, size_t& consumed) {
    consumed = 0;
    
    if (length < bytesNeeded_) {
        return true; // 需要更多数据
    }

    frame_.payloadLength = 0;
    for (size_t i = 0; i < bytesNeeded_; ++i) {
        frame_.payloadLength = (frame_.payloadLength << 8) | data[i];
    }

    // 防御超大载荷导致的内存耗尽（单帧上限 16MB）
    constexpr uint64_t kMaxPayloadLength = 16 * 1024 * 1024;
    if (frame_.payloadLength > kMaxPayloadLength) {
        setState(ParseState::ERROR);
        return false;
    }

    consumed = bytesNeeded_;
    setState(frame_.masked ? ParseState::NEED_MASK_KEY : ParseState::NEED_PAYLOAD);
    
    return true;
}

bool WebSocketFrameParser::parseMaskingKey(const uint8_t* data, size_t length, size_t& consumed) {
    consumed = 0;
    
    if (length < 4) {
        return true; // 需要更多数据
    }

    frame_.maskingKey = (static_cast<uint32_t>(data[0]) << 24) |
                       (static_cast<uint32_t>(data[1]) << 16) |
                       (static_cast<uint32_t>(data[2]) << 8) |
                       static_cast<uint32_t>(data[3]);

    consumed = 4;
    setState(ParseState::NEED_PAYLOAD);
    
    return true;
}

bool WebSocketFrameParser::parsePayload(const uint8_t* data, size_t length, size_t& consumed) {
    consumed = 0;
    
    size_t remainingPayload = frame_.payloadLength - payloadReceived_;
    size_t availableData = std::min(remainingPayload, length);
    
    if (availableData > 0) {
        // 扩展payload向量
        size_t oldSize = frame_.payload.size();
        frame_.payload.resize(oldSize + availableData);
        
        // 复制数据
        std::copy(data, data + availableData, frame_.payload.begin() + oldSize);
        
        // 如果有掩码，应用掩码
        if (frame_.masked) {
            uint8_t mask[4];
            mask[0] = (frame_.maskingKey >> 24) & 0xFF;
            mask[1] = (frame_.maskingKey >> 16) & 0xFF;
            mask[2] = (frame_.maskingKey >> 8) & 0xFF;
            mask[3] = frame_.maskingKey & 0xFF;

            size_t start = oldSize;
            size_t offset = payloadReceived_;
            size_t i = 0;

            // 优化：按4字节块处理
            for (; i + 4 <= availableData; i += 4) {
                for (size_t j = 0; j < 4; ++j) {
                    frame_.payload[start + i + j] ^= mask[(offset + i + j) % 4];
                }
            }
            // 处理剩余的字节
            for (; i < availableData; ++i) {
                frame_.payload[start + i] ^= mask[(offset + i) % 4];
            }
        }
        
        payloadReceived_ += availableData;
        consumed = availableData;
    }

    if (payloadReceived_ >= frame_.payloadLength) {
        setState(ParseState::COMPLETE);
    }

    return true;
}

// ===================== WebSocketFrameBuilder =====================

std::vector<uint8_t> WebSocketFrameBuilder::buildTextFrame(const std::string& text, bool masked) {
    std::vector<uint8_t> payload(text.begin(), text.end());
    return buildFrame(WebSocketOpcode::TEXT, payload, masked);
}

std::vector<uint8_t> WebSocketFrameBuilder::buildBinaryFrame(const std::vector<uint8_t>& data, bool masked) {
    return buildFrame(WebSocketOpcode::BINARY, data, masked);
}

std::vector<uint8_t> WebSocketFrameBuilder::buildCloseFrame(WebSocketCloseCode code, 
                                                           const std::string& reason, 
                                                           bool masked) {
    std::vector<uint8_t> payload;
    
    // 添加关闭状态码（大端序）
    uint16_t codeValue = static_cast<uint16_t>(code);
    payload.push_back((codeValue >> 8) & 0xFF);
    payload.push_back(codeValue & 0xFF);
    
    // 添加关闭原因
    if (!reason.empty()) {
        payload.insert(payload.end(), reason.begin(), reason.end());
    }
    
    return buildFrame(WebSocketOpcode::CLOSE, payload, masked);
}

std::vector<uint8_t> WebSocketFrameBuilder::buildPingFrame(const std::vector<uint8_t>& data, bool masked) {
    return buildFrame(WebSocketOpcode::PING, data, masked);
}

std::vector<uint8_t> WebSocketFrameBuilder::buildPongFrame(const std::vector<uint8_t>& data, bool masked) {
    return buildFrame(WebSocketOpcode::PONG, data, masked);
}

std::vector<uint8_t> WebSocketFrameBuilder::buildFrame(WebSocketOpcode opcode,
                                                      const std::vector<uint8_t>& payload,
                                                      bool masked) {
    std::vector<uint8_t> frame;
    
    // 第一个字节：FIN(1) + RSV(3) + Opcode(4)
    uint8_t firstByte = 0x80 | static_cast<uint8_t>(opcode); // FIN = 1, RSV = 000
    frame.push_back(firstByte);
    
    // 第二个字节开始：MASK + Payload length
    uint64_t payloadLength = payload.size();
    uint8_t maskBit = masked ? 0x80 : 0x00;
    
    if (payloadLength < 126) {
        frame.push_back(maskBit | static_cast<uint8_t>(payloadLength));
    } else if (payloadLength <= 0xFFFF) {
        frame.push_back(maskBit | 126);
        frame.push_back((payloadLength >> 8) & 0xFF);
        frame.push_back(payloadLength & 0xFF);
    } else {
        frame.push_back(maskBit | 127);
        for (int i = 7; i >= 0; --i) {
            frame.push_back((payloadLength >> (i * 8)) & 0xFF);
        }
    }
    
    // 掩码密钥（如果需要）
    uint32_t maskingKey = 0;
    if (masked) {
        maskingKey = generateMaskingKey();
        frame.push_back((maskingKey >> 24) & 0xFF);
        frame.push_back((maskingKey >> 16) & 0xFF);
        frame.push_back((maskingKey >> 8) & 0xFF);
        frame.push_back(maskingKey & 0xFF);
    }
    
    // 载荷数据
    std::vector<uint8_t> maskedPayload = payload;
    if (masked && !payload.empty()) {
        applyMask(maskedPayload, maskingKey);
    }
    
    frame.insert(frame.end(), maskedPayload.begin(), maskedPayload.end());
    
    return frame;
}

uint32_t WebSocketFrameBuilder::generateMaskingKey() {
    static std::random_device rd;
    static std::mt19937 gen(rd());
    static std::uniform_int_distribution<uint32_t> dis;
    return dis(gen);
}

void WebSocketFrameBuilder::applyMask(std::vector<uint8_t>& data, uint32_t maskingKey) {
    uint8_t mask[4];
    mask[0] = (maskingKey >> 24) & 0xFF;
    mask[1] = (maskingKey >> 16) & 0xFF;
    mask[2] = (maskingKey >> 8) & 0xFF;
    mask[3] = maskingKey & 0xFF;
    for (size_t i = 0; i < data.size(); ++i) {
        data[i] ^= mask[i % 4];
    }
}

} // namespace net
