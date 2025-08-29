// 架构决策:
// 1. 理由: 实时图像预览需要在文件上传过程中提供即时反馈，提升用户体验
// 2. 备选方案评估: 考虑过在前端处理，但服务端处理可以保证一致性且减少客户端计算负担
// 3. 上下文引用: 复用ImageProcessingService, WebSocketManager, FileTransferService
#pragma once

#include "ImageProcessingService.h"
#include "FileTransferService.h"
#include <memory>
#include <unordered_map>
#include <mutex>
#include <thread>
#include <queue>
#include <functional>

namespace chat {

// 简化的WebSocket连接接口，避免具体实现依赖
class IWebSocketConnection {
public:
    virtual ~IWebSocketConnection() = default;
    virtual void sendText(const std::string& text) = 0;
    virtual bool isConnected() const = 0;
};

/**
 * @brief 实时图像预览结果结构
 */
struct RealTimePreview {
    std::string sessionId;
    std::string fileId;
    std::string previewType;  // "thumbnail", "progress", "blur", "metadata"
    std::string dataUrl;      // Base64编码的预览图像
    base::ImageInfo imageInfo;
    int progress = 0;         // 处理进度 0-100
    bool isComplete = false;
    std::string errorMessage;
    double processingTimeMs = 0.0;
    
    // JSON序列化支持
    nlohmann::json toJson() const;
    static RealTimePreview fromJson(const nlohmann::json& j);
};

/**
 * @brief 实时预览配置
 */
struct RealTimePreviewConfig {
    int maxPreviewWidth = 300;       // 预览图最大宽度
    int maxPreviewHeight = 300;      // 预览图最大高度
    int thumbnailQuality = 75;       // 缩略图质量
    bool enableProgressPreview = true; // 是否启用进度预览
    bool enableBlurPreview = true;     // 是否启用模糊预览
    bool enableMetadataExtraction = true; // 是否提取元数据
    double updateIntervalMs = 100.0;   // 更新间隔（毫秒）
    
    nlohmann::json toJson() const;
    static RealTimePreviewConfig fromJson(const nlohmann::json& j);
};

/**
 * @brief 实时图像处理预览服务
 * 提供文件上传过程中的实时图像预览功能
 */
class RealTimeImagePreviewService {
public:
    explicit RealTimeImagePreviewService(
        std::shared_ptr<base::ImageProcessingService> imageService,
        std::shared_ptr<FileTransferService> fileService
    );
    
    ~RealTimeImagePreviewService();
    
    // 服务生命周期
    bool initialize();
    void shutdown();
    
    // 预览会话管理
    bool startPreviewSession(
        const std::string& sessionId,
        const std::string& fileId,
        const std::string& fileName,
        std::shared_ptr<IWebSocketConnection> connection,
        const RealTimePreviewConfig& config = RealTimePreviewConfig{}
    );
    
    bool stopPreviewSession(const std::string& sessionId);
    
    // 文件块处理回调
    void onFileChunkUploaded(
        const std::string& fileId,
        int chunkIndex,
        int totalChunks,
        const std::vector<uint8_t>& chunkData
    );
    
    // 文件上传完成回调
    void onFileUploadComplete(
        const std::string& fileId,
        const std::string& filePath
    );
    
    // WebSocket消息处理
    void handleWebSocketMessage(
        const std::string& sessionId,
        const nlohmann::json& message
    );
    
    // 统计信息
    nlohmann::json getServiceStats() const;
    
private:
    struct PreviewSession {
        std::string sessionId;
        std::string fileId;
        std::string fileName;
        std::weak_ptr<IWebSocketConnection> connection;
        RealTimePreviewConfig config;
        std::vector<uint8_t> accumulatedData;
        int chunksReceived = 0;
        int totalChunks = 0;
        bool isActive = true;
        std::chrono::steady_clock::time_point startTime;
        
        PreviewSession(const std::string& sid, const std::string& fid, 
                      const std::string& fname,
                      std::shared_ptr<IWebSocketConnection> conn,
                      const RealTimePreviewConfig& cfg)
            : sessionId(sid), fileId(fid), fileName(fname), 
              connection(conn), config(cfg),
              startTime(std::chrono::steady_clock::now()) {}
    };
    
    // 工作线程相关
    void previewWorkerThread();
    void processPreviewRequest(const std::string& sessionId);
    
    // 预览生成
    RealTimePreview generateProgressPreview(
        const PreviewSession& session
    );
    
    RealTimePreview generateThumbnailPreview(
        const PreviewSession& session,
        const std::string& tempFilePath
    );
    
    RealTimePreview generateBlurPreview(
        const PreviewSession& session,
        const std::string& tempFilePath
    );
    
    RealTimePreview generateMetadataPreview(
        const PreviewSession& session,
        const std::string& tempFilePath
    );
    
    // 辅助方法
    std::string createTempFile(
        const std::vector<uint8_t>& data,
        const std::string& extension
    );
    
    std::string imageToBase64DataUrl(
        const std::string& imagePath,
        const std::string& format = "jpeg"
    );
    
    void sendPreviewUpdate(
        std::shared_ptr<IWebSocketConnection> connection,
        const RealTimePreview& preview
    );
    
    void cleanupSession(const std::string& sessionId);
    
    // 依赖服务
    std::shared_ptr<base::ImageProcessingService> imageService_;
    std::shared_ptr<FileTransferService> fileService_;
    
    // 会话管理
    mutable std::mutex sessionsMutex_;
    std::unordered_map<std::string, std::unique_ptr<PreviewSession>> sessions_;
    
    // 工作队列
    mutable std::mutex queueMutex_;
    std::queue<std::string> previewQueue_;
    std::condition_variable queueCondition_;
    
    // 工作线程
    std::vector<std::thread> workerThreads_;
    std::atomic<bool> isRunning_{false};
    
    // 统计信息
    mutable std::mutex statsMutex_;
    struct {
        uint64_t sessionsCreated = 0;
        uint64_t previewsGenerated = 0;
        uint64_t totalProcessingTimeMs = 0;
        uint64_t chunksProcessed = 0;
        uint64_t errorsEncountered = 0;
    } stats_;
};

} // namespace chat
