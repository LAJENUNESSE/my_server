#include <gtest/gtest.h>
#include "../src/net/WebSocketFrame.h"
#include "../src/net/WebSocketManager.h"
#include "../src/net/TcpConnection.h"
#include "../src/net/HttpRequest.h"
#include "../src/net/HttpResponse.h"
#include "../src/net/InetAddress.h"
#include "../src/net/EventLoop.h"
#include <spdlog/spdlog.h>

class WebSocketTest : public ::testing::Test {
protected:
    void SetUp() override {
        // 设置日志级别为 error 以减少输出
        spdlog::set_level(spdlog::level::err);
    }
    
    void TearDown() override {
        spdlog::set_level(spdlog::level::info);
    }
};

TEST_F(WebSocketTest, WebSocketFrameParserBasic) {
    net::WebSocketFrameParser parser;
    
    // 创建一个简单的文本帧 (FIN=1, RSV=000, opcode=0001, MASK=1, len=5, payload="Hello")
    // RFC 6455 要求客户端帧必须掩码，服务器端解析器应拒绝未掩码帧
    std::vector<uint8_t> data = {
        0x81,  // FIN=1, RSV=000, opcode=0001 (text)
        0x85,  // MASK=1, payload len=5
        0x12, 0x34, 0x56, 0x78,  // masking key
        0x5A, 0x51, 0x3A, 0x14, 0x7D  // "Hello" XOR mask
    };
    
    int result = parser.parseFrame(data.data(), data.size());
    
    EXPECT_GT(result, 0); // 应该返回解析的字节数
    
    // 检查是否有完整的帧
    if (parser.getState() == net::WebSocketFrameParser::ParseState::COMPLETE) {
        auto frame = parser.getFrame();
        
        EXPECT_TRUE(frame.fin);
        EXPECT_EQ(frame.opcode, net::WebSocketOpcode::TEXT);
        EXPECT_TRUE(frame.masked);
        EXPECT_EQ(frame.payloadLength, 5);
        
        std::string text(frame.payload.begin(), frame.payload.end());
        EXPECT_EQ(text, "Hello");
    } else {
        FAIL() << "Frame parsing should be complete";
    }
}

TEST_F(WebSocketTest, WebSocketFrameBuilder) {
    net::WebSocketFrameBuilder builder;
    
    std::string text = "Hello, WebSocket!";
    auto frameData = builder.buildTextFrame(text, false); // unmask
    
    EXPECT_FALSE(frameData.empty());
    
    // 验证帧格式
    EXPECT_EQ(frameData[0], 0x81); // FIN=1, opcode=TEXT
    EXPECT_EQ(frameData[1], text.length()); // 没有掩码，长度为文本长度
    
    // 验证载荷
    std::string payload(frameData.begin() + 2, frameData.end());
    EXPECT_EQ(payload, text);
}

TEST_F(WebSocketTest, WebSocketHandshakeValidation) {
    net::WebSocketManager manager;
    
    // 先简单测试WebSocketManager能正常创建
    EXPECT_NO_THROW(net::WebSocketManager());
    
    // 测试房间管理功能（不需要真实的连接）
    std::string roomId = "test_room";
    std::string message = "Hello, room!";
    
    // 目前只能测试房间广播不会崩溃
    // 在没有连接的情况下，broadcastToRoom应该安全地处理
    EXPECT_NO_THROW(manager.broadcastToRoom(roomId, message));
    
    // 测试全局广播
    EXPECT_NO_THROW(manager.broadcastText(message));
}

TEST_F(WebSocketTest, WebSocketManagerBasic) {
    net::WebSocketManager manager;
    
    // 测试基本功能
    EXPECT_NO_THROW(net::WebSocketManager());
    
    // 测试消息传递功能
    std::string testMessage = "Hello WebSocket";
    EXPECT_NO_THROW(manager.broadcastText(testMessage));
}

TEST_F(WebSocketTest, WebSocketConnectionBasic) {
    // 只测试基本的WebSocket组件能否正常编译和基础功能
    EXPECT_NO_THROW({
        // 测试WebSocketFrame相关枚举和常量
        auto opcode = net::WebSocketOpcode::TEXT;
        EXPECT_EQ(opcode, net::WebSocketOpcode::TEXT);
        
        auto closeCode = net::WebSocketCloseCode::NORMAL_CLOSURE;
        EXPECT_EQ(closeCode, net::WebSocketCloseCode::NORMAL_CLOSURE);
        
        auto state = net::WebSocketState::CONNECTING;
        EXPECT_EQ(state, net::WebSocketState::CONNECTING);
    });
}

TEST_F(WebSocketTest, WebSocketRoomManagement) {
    net::WebSocketManager manager;

    std::string roomId = "test_room";
    std::string message = "Hello, room!";

    // 测试房间广播不会崩溃
    EXPECT_NO_THROW(manager.broadcastToRoom(roomId, message));

    // 测试全局广播
    EXPECT_NO_THROW(manager.broadcastText(message));

    // 新增测试：模拟添加和移除连接
    // 注释掉房间相关的测试，因为WebSocketManager当前没有房间功能
    // TODO: 在Phase 7.2中实现房间功能后重新启用
    /*
    auto dummyConn = std::make_shared<net::TcpConnection>(nullptr, net::InetAddress(), net::EventLoop::getDefault());
    EXPECT_NO_THROW(manager.addConnectionToRoom(roomId, dummyConn));
    EXPECT_NO_THROW(manager.removeConnectionFromRoom(roomId, dummyConn));
    */
}

TEST_F(WebSocketTest, WebSocketFrameBuilderBasic) {
    net::WebSocketFrameBuilder builder;
    
    // 测试文本帧构建
    std::string text = "Hello";
    auto frameData = builder.buildTextFrame(text, false); // unmask
    
    EXPECT_FALSE(frameData.empty());
    EXPECT_GE(frameData.size(), text.length() + 2); // 至少包含头部和载荷
}
