#pragma once

#include <vector>
#include <string>
#include <cstdint>

namespace net {

/**
 * @brief WebSocket操作码枚举
 */
enum class WebSocketOpcode : uint8_t {
    CONTINUATION = 0x0,  // 继续帧
    TEXT = 0x1,         // 文本帧
    BINARY = 0x2,       // 二进制帧
    CLOSE = 0x8,        // 关闭帧
    PING = 0x9,         // Ping帧
    PONG = 0xA          // Pong帧
};

/**
 * @brief WebSocket关闭状态码
 */
enum class WebSocketCloseCode : uint16_t {
    NORMAL_CLOSURE = 1000,             // 正常关闭
    GOING_AWAY = 1001,                 // 端点离开
    PROTOCOL_ERROR = 1002,             // 协议错误
    UNSUPPORTED_DATA = 1003,           // 不支持的数据类型
    INVALID_FRAME_PAYLOAD_DATA = 1007, // 无效的帧载荷数据
    POLICY_VIOLATION = 1008,           // 违反策略
    MESSAGE_TOO_BIG = 1009,            // 消息过大
    INTERNAL_ERROR = 1011              // 内部错误
};

/**
 * @brief WebSocket帧结构
 */
struct WebSocketFrame {
    bool fin;                      // 是否为最后一帧
    bool rsv1, rsv2, rsv3;         // 保留位
    WebSocketOpcode opcode;        // 操作码
    bool masked;                   // 是否有掩码
    uint64_t payloadLength;        // 载荷长度
    uint32_t maskingKey;           // 掩码密钥（如果masked为true）
    std::vector<uint8_t> payload;  // 载荷数据

    WebSocketFrame()
        : fin(false), rsv1(false), rsv2(false), rsv3(false),
          opcode(WebSocketOpcode::TEXT), masked(false),
          payloadLength(0), maskingKey(0) {}
};

/**
 * @brief WebSocket帧解析器
 */
class WebSocketFrameParser {
public:
    /**
     * @brief 解析状态
     */
    enum class ParseState {
        NEED_HEADER,      // 需要帧头
        NEED_PAYLOAD_LEN, // 需要载荷长度
        NEED_MASK_KEY,    // 需要掩码密钥
        NEED_PAYLOAD,     // 需要载荷数据
        COMPLETE,         // 解析完成
        ERROR             // 解析错误
    };

    WebSocketFrameParser();
    ~WebSocketFrameParser() = default;

    /**
     * @brief 解析WebSocket帧
     * @param data 数据缓冲区
     * @param length 数据长度
     * @return 解析的字节数，-1表示错误
     */
    int parseFrame(const uint8_t* data, size_t length);

    /**
     * @brief 获取解析状态
     * @return 当前解析状态
     */
    ParseState getState() const { return state_; }

    /**
     * @brief 获取解析完成的帧
     * @return WebSocket帧引用
     */
    const WebSocketFrame& getFrame() const { return frame_; }

    /**
     * @brief 重置解析器状态
     */
    void reset();

    /**
     * @brief 检查是否解析完成
     * @return 是否完成
     */
    bool isComplete() const { return state_ == ParseState::COMPLETE; }

    /**
     * @brief 检查是否有错误
     * @return 是否有错误
     */
    bool hasError() const { return state_ == ParseState::ERROR; }

private:
    ParseState state_;
    WebSocketFrame frame_;
    size_t bytesNeeded_;     // 当前阶段还需要的字节数
    size_t payloadReceived_; // 已接收的载荷字节数

    void setState(ParseState state);
    bool parseHeader(const uint8_t* data, size_t length, size_t& consumed);
    bool parsePayloadLength(const uint8_t* data, size_t length, size_t& consumed);
    bool parseMaskingKey(const uint8_t* data, size_t length, size_t& consumed);
    bool parsePayload(const uint8_t* data, size_t length, size_t& consumed);
};

/**
 * @brief WebSocket帧构建器
 */
class WebSocketFrameBuilder {
public:
    /**
     * @brief 构建文本帧
     * @param text 文本内容
     * @param masked 是否使用掩码
     * @return 帧数据
     */
    static std::vector<uint8_t> buildTextFrame(const std::string& text, bool masked = false);

    /**
     * @brief 构建二进制帧
     * @param data 二进制数据
     * @param masked 是否使用掩码
     * @return 帧数据
     */
    static std::vector<uint8_t> buildBinaryFrame(const std::vector<uint8_t>& data, bool masked = false);

    /**
     * @brief 构建关闭帧
     * @param code 关闭状态码
     * @param reason 关闭原因
     * @param masked 是否使用掩码
     * @return 帧数据
     */
    static std::vector<uint8_t> buildCloseFrame(WebSocketCloseCode code, 
                                               const std::string& reason = "", 
                                               bool masked = false);

    /**
     * @brief 构建Ping帧
     * @param data Ping数据
     * @param masked 是否使用掩码
     * @return 帧数据
     */
    static std::vector<uint8_t> buildPingFrame(const std::vector<uint8_t>& data = {}, bool masked = false);

    /**
     * @brief 构建Pong帧
     * @param data Pong数据
     * @param masked 是否使用掩码
     * @return 帧数据
     */
    static std::vector<uint8_t> buildPongFrame(const std::vector<uint8_t>& data = {}, bool masked = false);

private:
    static std::vector<uint8_t> buildFrame(WebSocketOpcode opcode,
                                          const std::vector<uint8_t>& payload,
                                          bool masked = false);
    static uint32_t generateMaskingKey();
    static void applyMask(std::vector<uint8_t>& data, uint32_t maskingKey);
};

} // namespace net
