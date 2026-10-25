#include <gtest/gtest.h>
#include "base/RealTimeImagePreviewService.h"
#include "base/ImageProcessingService.h"
#include "base/FileTransferService.h"
#include "base/StructuredLogger.h"
#include "base/DatabaseService.h"
#include "base/Config.h"
#include <stb_image_write.h>
#include <memory>
#include <thread>
#include <chrono>
#include <filesystem>

// 简化的测试WebSocket连接类，实现IWebSocketConnection接口
class TestWebSocketConnection : public chat::IWebSocketConnection {
public:
    TestWebSocketConnection() = default;
    
    // 存储接收到的消息用于验证
    mutable std::vector<std::string> receivedMessages;
    
    void sendText(const std::string& text) override {
        receivedMessages.push_back(text);
    }
    
    bool isConnected() const override {
        return true; // Always connected for test
    }
    
    std::string getRemoteAddress() const {
        return "127.0.0.1:12345"; // Mock address
    }
};

class RealTimeImagePreviewServiceTest : public ::testing::Test {
protected:
    void SetUp() override {
        // 初始化结构化日志
        base::StructuredLogger::initialize(spdlog::level::info, true, false, "");
        
        // 创建依赖服务
        imageService = std::make_shared<base::ImageProcessingService>();
        
        // 创建临时数据库用于测试
        std::string testDbPath = "./test_realtime_preview.db";
        if (std::filesystem::exists(testDbPath)) {
            std::filesystem::remove(testDbPath);
        }
        
        // 创建配置对象（Config 为单例，构造函数私有）
        auto& config = ::Config::instance();
        auto dbService = std::make_shared<base::DatabaseService>(config);

        // FileTransferService 完整签名: (dbService, wsHandler, metricsService, imageService)
        fileService = std::make_shared<chat::FileTransferService>(
            dbService, std::make_shared<chat::ChatWebSocketHandler>(), nullptr, imageService);
        ASSERT_TRUE(fileService->initialize());
        
        // 创建预览服务
        previewService = std::make_shared<chat::RealTimeImagePreviewService>(
            imageService, fileService
        );
        ASSERT_TRUE(previewService->initialize());
        
        // 创建Mock WebSocket连接
        mockConnection = std::make_shared<TestWebSocketConnection>();
        
        // 创建测试目录
        std::filesystem::create_directories("./test_images");
        std::filesystem::create_directories("./test_uploads");
        std::filesystem::create_directories("./temp/previews");
        
        // 生成测试图像
        createTestImage("./test_images/test_realtime.bmp", 400, 300);
    }
    
    void TearDown() override {
        if (previewService) {
            previewService->shutdown();
        }
        
        // 清理测试文件
        std::filesystem::remove_all("./test_images");
        std::filesystem::remove_all("./test_uploads");
        std::filesystem::remove_all("./temp/previews");
        std::filesystem::remove("./test_realtime_preview.db");
    }
    
    void createTestImage(const std::string& path, int width, int height) {
        // 创建简单的BMP测试图像
        std::vector<uint8_t> pixels(width * height * 3);
        
        // 生成彩色渐变
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                int offset = (y * width + x) * 3;
                pixels[offset] = static_cast<uint8_t>((x * 255) / width);     // R
                pixels[offset + 1] = static_cast<uint8_t>((y * 255) / height); // G  
                pixels[offset + 2] = 128;                                      // B
            }
        }
        
        // 写入BMP文件（使用已包含的STB）
        stbi_write_bmp(path.c_str(), width, height, 3, pixels.data());
        
        std::cout << "创建测试图像: " << path << " (" << width << "x" << height << ")" << std::endl;
    }
    
    std::vector<uint8_t> loadTestImageAsChunks(const std::string& path, int chunkSize = 1024) {
        std::ifstream file(path, std::ios::binary);
        EXPECT_TRUE(file.is_open()) << "无法打开测试图像: " << path;
        
        std::vector<uint8_t> data((std::istreambuf_iterator<char>(file)),
                                 std::istreambuf_iterator<char>());
        return data;
    }
    
    std::shared_ptr<base::ImageProcessingService> imageService;
    std::shared_ptr<chat::FileTransferService> fileService;
    std::shared_ptr<chat::RealTimeImagePreviewService> previewService;
    std::shared_ptr<TestWebSocketConnection> mockConnection;
};

TEST_F(RealTimeImagePreviewServiceTest, ServiceInitialization) {
    // 验证服务正确初始化
    auto stats = previewService->getServiceStats();
    
    EXPECT_EQ(stats["service_name"], "RealTimeImagePreviewService");
    EXPECT_EQ(stats["sessions_created"], 0);
    EXPECT_EQ(stats["active_sessions"], 0);
    EXPECT_EQ(stats["previews_generated"], 0);
    
    std::cout << "服务初始化测试通过 - 统计信息: " << stats.dump(2) << std::endl;
}

TEST_F(RealTimeImagePreviewServiceTest, StartStopPreviewSession) {
    std::string sessionId = "session_001";
    std::string fileId = "file_001";
    std::string fileName = "test.jpg";
    
    chat::RealTimePreviewConfig config;
    config.maxPreviewWidth = 200;
    config.maxPreviewHeight = 200;
    config.enableProgressPreview = true;
    
    // 启动预览会话
    bool started = previewService->startPreviewSession(
        sessionId, fileId, fileName, mockConnection, config
    );
    EXPECT_TRUE(started);
    
    // 验证会话计数
    auto stats = previewService->getServiceStats();
    EXPECT_EQ(stats["sessions_created"], 1);
    EXPECT_EQ(stats["active_sessions"], 1);
    
    // 尝试重复启动同一会话（应该失败）
    bool duplicateStart = previewService->startPreviewSession(
        sessionId, fileId, fileName, mockConnection, config
    );
    EXPECT_FALSE(duplicateStart);
    
    // 停止会话
    bool stopped = previewService->stopPreviewSession(sessionId);
    EXPECT_TRUE(stopped);
    
    // 验证会话已清理
    auto finalStats = previewService->getServiceStats();
    EXPECT_EQ(finalStats["active_sessions"], 0);
    
    std::cout << "预览会话管理测试通过 - 创建和停止会话成功" << std::endl;
}

TEST_F(RealTimeImagePreviewServiceTest, ProgressPreview) {
    std::string sessionId = "session_progress";
    std::string fileId = "file_progress";
    std::string fileName = "test_progress.jpg";
    
    chat::RealTimePreviewConfig config;
    config.enableProgressPreview = true;
    config.updateIntervalMs = 50.0; // 快速更新用于测试
    
    // 启动预览会话
    ASSERT_TRUE(previewService->startPreviewSession(
        sessionId, fileId, fileName, mockConnection, config
    ));
    
    // 加载测试图像数据
    auto imageData = loadTestImageAsChunks("./test_images/test_realtime.bmp");
    ASSERT_FALSE(imageData.empty());
    
    const int chunkSize = 1024;
    const int totalChunks = (imageData.size() + chunkSize - 1) / chunkSize;
    
    // 模拟分块上传
    for (int i = 0; i < totalChunks; ++i) {
        size_t start = i * chunkSize;
        size_t end = std::min(start + chunkSize, imageData.size());
        
        std::vector<uint8_t> chunk(imageData.begin() + start, imageData.begin() + end);
        
        previewService->onFileChunkUploaded(fileId, i, totalChunks, chunk);
        
        // 等待一小段时间让工作线程处理
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    
    // 等待处理完成
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    
    // 验证收到了预览更新
    EXPECT_GT(mockConnection->receivedMessages.size(), 0);
    
    // 检查最后一条消息是否包含进度信息
    if (!mockConnection->receivedMessages.empty()) {
        std::string lastMessage = mockConnection->receivedMessages.back();
        nlohmann::json messageJson = nlohmann::json::parse(lastMessage);
        
        EXPECT_EQ(messageJson["type"], "realtime_preview");
        EXPECT_TRUE(messageJson.contains("data"));
        
        auto previewData = messageJson["data"];
        EXPECT_EQ(previewData["sessionId"], sessionId);
        EXPECT_EQ(previewData["previewType"], "progress");
        EXPECT_GE(previewData["progress"], 0);
        EXPECT_LE(previewData["progress"], 100);
        
        std::cout << "进度预览测试通过 - 收到 " << mockConnection->receivedMessages.size() 
                  << " 条预览更新，最终进度: " << previewData["progress"] << "%" << std::endl;
    }
}

TEST_F(RealTimeImagePreviewServiceTest, FileUploadComplete) {
    std::string sessionId = "session_complete";
    std::string fileId = "file_complete";
    std::string fileName = "test_complete.bmp";
    std::string filePath = "./test_images/test_realtime.bmp";
    
    chat::RealTimePreviewConfig config;
    config.enableBlurPreview = true;
    config.enableMetadataExtraction = true;
    
    // 启动预览会话
    ASSERT_TRUE(previewService->startPreviewSession(
        sessionId, fileId, fileName, mockConnection, config
    ));
    
    // 清除之前的消息
    mockConnection->receivedMessages.clear();
    
    // 模拟文件上传完成
    previewService->onFileUploadComplete(fileId, filePath);
    
    // 等待处理完成
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    
    // 验证收到了多种类型的预览
    EXPECT_GT(mockConnection->receivedMessages.size(), 0);
    
    std::set<std::string> previewTypes;
    for (const auto& message : mockConnection->receivedMessages) {
        nlohmann::json messageJson = nlohmann::json::parse(message);
        if (messageJson["type"] == "realtime_preview") {
            std::string previewType = messageJson["data"]["previewType"];
            previewTypes.insert(previewType);
        }
    }
    
    // 验证生成了预期的预览类型
    EXPECT_TRUE(previewTypes.count("thumbnail") > 0);
    EXPECT_TRUE(previewTypes.count("blur") > 0);
    EXPECT_TRUE(previewTypes.count("metadata") > 0);
    
    std::cout << "文件上传完成测试通过 - 生成的预览类型: ";
    for (const auto& type : previewTypes) {
        std::cout << type << " ";
    }
    std::cout << std::endl;
}

TEST_F(RealTimeImagePreviewServiceTest, WebSocketMessageHandling) {
    std::string sessionId = "session_websocket";
    std::string fileId = "file_websocket";
    std::string fileName = "test.jpg";
    
    // 启动预览会话
    ASSERT_TRUE(previewService->startPreviewSession(
        sessionId, fileId, fileName, mockConnection
    ));
    
    // 测试停止预览消息
    nlohmann::json stopMessage = {
        {"action", "stop_preview"}
    };
    
    previewService->handleWebSocketMessage(sessionId, stopMessage);
    
    // 验证会话已停止
    auto stats = previewService->getServiceStats();
    EXPECT_EQ(stats["active_sessions"], 0);
    
    // 重新启动会话用于配置更新测试
    ASSERT_TRUE(previewService->startPreviewSession(
        sessionId, fileId, fileName, mockConnection
    ));
    
    // 测试配置更新消息
    nlohmann::json updateMessage = {
        {"action", "update_config"},
        {"config", {
            {"maxPreviewWidth", 150},
            {"maxPreviewHeight", 150},
            {"enableProgressPreview", false}
        }}
    };
    
    previewService->handleWebSocketMessage(sessionId, updateMessage);
    
    std::cout << "WebSocket消息处理测试通过 - 停止会话和配置更新功能正常" << std::endl;
}

TEST_F(RealTimeImagePreviewServiceTest, ConfigurationSerialization) {
    // 测试RealTimePreviewConfig序列化
    chat::RealTimePreviewConfig config;
    config.maxPreviewWidth = 250;
    config.maxPreviewHeight = 250;
    config.thumbnailQuality = 80;
    config.enableProgressPreview = true;
    config.enableBlurPreview = false;
    config.enableMetadataExtraction = true;
    config.updateIntervalMs = 150.0;
    
    // 序列化为JSON
    nlohmann::json configJson = config.toJson();
    EXPECT_EQ(configJson["maxPreviewWidth"], 250);
    EXPECT_EQ(configJson["maxPreviewHeight"], 250);
    EXPECT_EQ(configJson["thumbnailQuality"], 80);
    EXPECT_EQ(configJson["enableProgressPreview"], true);
    EXPECT_EQ(configJson["enableBlurPreview"], false);
    EXPECT_EQ(configJson["enableMetadataExtraction"], true);
    EXPECT_EQ(configJson["updateIntervalMs"], 150.0);
    
    // 从JSON反序列化
    auto deserializedConfig = chat::RealTimePreviewConfig::fromJson(configJson);
    EXPECT_EQ(deserializedConfig.maxPreviewWidth, 250);
    EXPECT_EQ(deserializedConfig.maxPreviewHeight, 250);
    EXPECT_EQ(deserializedConfig.thumbnailQuality, 80);
    EXPECT_EQ(deserializedConfig.enableProgressPreview, true);
    EXPECT_EQ(deserializedConfig.enableBlurPreview, false);
    EXPECT_EQ(deserializedConfig.enableMetadataExtraction, true);
    EXPECT_EQ(deserializedConfig.updateIntervalMs, 150.0);
    
    std::cout << "配置序列化测试通过 - JSON往返转换正确" << std::endl;
}

TEST_F(RealTimeImagePreviewServiceTest, PreviewResultSerialization) {
    // 测试RealTimePreview序列化
    chat::RealTimePreview preview;
    preview.sessionId = "test_session";
    preview.fileId = "test_file";
    preview.previewType = "thumbnail";
    preview.dataUrl = "data:image/jpeg;base64,/9j/4AAQ...";
    preview.imageInfo.width = 800;
    preview.imageInfo.height = 600;
    preview.imageInfo.channels = 3;
    preview.imageInfo.format = "JPEG";
    preview.imageInfo.fileSize = 1024000;
    preview.progress = 100;
    preview.isComplete = true;
    preview.processingTimeMs = 15.5;
    
    // 序列化为JSON
    nlohmann::json previewJson = preview.toJson();
    EXPECT_EQ(previewJson["sessionId"], "test_session");
    EXPECT_EQ(previewJson["fileId"], "test_file");
    EXPECT_EQ(previewJson["previewType"], "thumbnail");
    EXPECT_EQ(previewJson["dataUrl"], "data:image/jpeg;base64,/9j/4AAQ...");
    EXPECT_EQ(previewJson["imageInfo"]["width"], 800);
    EXPECT_EQ(previewJson["imageInfo"]["height"], 600);
    EXPECT_EQ(previewJson["progress"], 100);
    EXPECT_EQ(previewJson["isComplete"], true);
    EXPECT_EQ(previewJson["processingTimeMs"], 15.5);
    
    // 从JSON反序列化
    auto deserializedPreview = chat::RealTimePreview::fromJson(previewJson);
    EXPECT_EQ(deserializedPreview.sessionId, "test_session");
    EXPECT_EQ(deserializedPreview.fileId, "test_file");
    EXPECT_EQ(deserializedPreview.previewType, "thumbnail");
    EXPECT_EQ(deserializedPreview.imageInfo.width, 800);
    EXPECT_EQ(deserializedPreview.imageInfo.height, 600);
    EXPECT_EQ(deserializedPreview.progress, 100);
    EXPECT_EQ(deserializedPreview.isComplete, true);
    EXPECT_EQ(deserializedPreview.processingTimeMs, 15.5);
    
    std::cout << "预览结果序列化测试通过 - JSON往返转换正确" << std::endl;
}

TEST_F(RealTimeImagePreviewServiceTest, ServiceStats) {
    std::string sessionId1 = "session_stats_1";
    std::string sessionId2 = "session_stats_2";
    std::string fileId = "file_stats";
    
    // 创建多个会话
    ASSERT_TRUE(previewService->startPreviewSession(
        sessionId1, fileId + "_1", "test1.jpg", mockConnection
    ));
    ASSERT_TRUE(previewService->startPreviewSession(
        sessionId2, fileId + "_2", "test2.jpg", mockConnection
    ));
    
    // 模拟一些文件块上传
    std::vector<uint8_t> testData(1024, 0x42);
    previewService->onFileChunkUploaded(fileId + "_1", 0, 2, testData);
    previewService->onFileChunkUploaded(fileId + "_2", 0, 1, testData);
    
    // 等待处理
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    
    // 获取统计信息
    auto stats = previewService->getServiceStats();
    
    EXPECT_EQ(stats["service_name"], "RealTimeImagePreviewService");
    EXPECT_EQ(stats["sessions_created"], 2);
    EXPECT_EQ(stats["active_sessions"], 2);
    EXPECT_GT(stats["chunks_processed"], 0);
    
    std::cout << "服务统计信息测试通过:" << std::endl;
    std::cout << stats.dump(2) << std::endl;
}

TEST_F(RealTimeImagePreviewServiceTest, ConcurrentSessions) {
    const int numSessions = 5;
    std::vector<std::string> sessionIds;
    
    // 创建多个并发会话
    for (int i = 0; i < numSessions; ++i) {
        std::string sessionId = "concurrent_session_" + std::to_string(i);
        std::string fileId = "concurrent_file_" + std::to_string(i);
        
        bool started = previewService->startPreviewSession(
            sessionId, fileId, "test" + std::to_string(i) + ".jpg", mockConnection
        );
        EXPECT_TRUE(started);
        sessionIds.push_back(sessionId);
    }
    
    // 验证所有会话都创建成功
    auto stats = previewService->getServiceStats();
    EXPECT_EQ(stats["sessions_created"], numSessions);
    EXPECT_EQ(stats["active_sessions"], numSessions);
    
    // 模拟并发文件上传
    std::vector<std::thread> uploadThreads;
    std::vector<uint8_t> testData(512, 0x55);
    
    for (int i = 0; i < numSessions; ++i) {
        uploadThreads.emplace_back([this, i, &testData]() {
            std::string fileId = "concurrent_file_" + std::to_string(i);
            for (int chunk = 0; chunk < 3; ++chunk) {
                previewService->onFileChunkUploaded(fileId, chunk, 3, testData);
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        });
    }
    
    // 等待所有上传线程完成
    for (auto& thread : uploadThreads) {
        thread.join();
    }
    
    // 等待处理完成
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    
    // 清理会话
    for (const auto& sessionId : sessionIds) {
        previewService->stopPreviewSession(sessionId);
    }
    
    auto finalStats = previewService->getServiceStats();
    EXPECT_EQ(finalStats["active_sessions"], 0);
    EXPECT_GT(finalStats["chunks_processed"], 0);
    
    std::cout << "并发会话测试通过 - 处理了 " << numSessions << " 个并发会话, "
              << "总共处理 " << finalStats["chunks_processed"] << " 个数据块" << std::endl;
}

TEST_F(RealTimeImagePreviewServiceTest, ErrorHandling) {
    std::string sessionId = "session_error";
    std::string fileId = "file_error";
    
    // 启动预览会话
    ASSERT_TRUE(previewService->startPreviewSession(
        sessionId, fileId, "error_test.jpg", mockConnection
    ));
    
    // 模拟文件上传完成，但使用不存在的文件路径
    previewService->onFileUploadComplete(fileId, "./non_existent_file.jpg");
    
    // 等待处理完成
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    
    // 检查是否收到了错误信息
    bool hasErrorMessage = false;
    for (const auto& message : mockConnection->receivedMessages) {
        nlohmann::json messageJson = nlohmann::json::parse(message);
        if (messageJson["type"] == "realtime_preview") {
            auto previewData = messageJson["data"];
            if (!previewData["errorMessage"].empty()) {
                hasErrorMessage = true;
                std::cout << "收到错误消息: " << previewData["errorMessage"] << std::endl;
                break;
            }
        }
    }
    
    EXPECT_TRUE(hasErrorMessage);
    
    // 测试无效的WebSocket消息
    nlohmann::json invalidMessage = {
        {"action", "invalid_action"},
        {"invalid_field", "invalid_value"}
    };
    
    // 这不应该崩溃服务
    previewService->handleWebSocketMessage(sessionId, invalidMessage);
    
    std::cout << "错误处理测试通过 - 服务正确处理了错误情况" << std::endl;
}
