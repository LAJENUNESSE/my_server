#pragma once

#include "DatabaseService.h"
#include "ChatWebSocketHandler.h"
#include "MetricsService.h"
#include "ImageProcessingService.h"
#include "StructuredLogger.h"
#include <memory>
#include <string>
#include <vector>
#include <chrono>
#include <mutex>
#include <atomic>
#include <unordered_map>
#include <functional>
#include <fstream>
#include <nlohmann/json.hpp>

namespace chat {

// 架构决策:
// 1. 理由: 文件传输需要支持大文件分片上传、进度跟踪、断点续传和多媒体处理
// 2. 备选方案评估: 考虑过独立文件服务器，但集成到现有聊天系统更符合架构一致性
// 3. 上下文引用: 复用 DatabaseService 存储、ChatWebSocketHandler 通知、MetricsService 监控

/**
 * @brief 文件类型枚举
 */
enum class FileType {
    UNKNOWN = 0,
    IMAGE = 1,      // 图片文件
    AUDIO = 2,      // 音频文件  
    VIDEO = 3,      // 视频文件
    DOCUMENT = 4,   // 文档文件
    ARCHIVE = 5     // 压缩文件
};

/**
 * @brief 传输状态枚举
 */
enum class TransferStatus {
    PENDING = 0,    // 等待开始
    UPLOADING = 1,  // 上传中
    PROCESSING = 2, // 处理中（压缩、转码等）
    COMPLETED = 3,  // 完成
    FAILED = 4,     // 失败
    CANCELLED = 5   // 已取消
};

/**
 * @brief 文件分片信息
 */
struct FileChunk {
    std::string chunkId;        // 分片ID
    std::string fileId;         // 文件ID
    int chunkIndex;             // 分片索引（从0开始）
    size_t chunkSize;           // 分片大小
    size_t offset;              // 文件偏移量
    std::string checksum;       // 分片校验和
    bool isUploaded;            // 是否已上传
    std::chrono::system_clock::time_point uploadTime; // 上传时间
    
    FileChunk() : chunkIndex(0), chunkSize(0), offset(0), isUploaded(false) {}
};

/**
 * @brief 文件传输信息
 */
struct FileTransferInfo {
    std::string fileId;         // 文件唯一ID
    std::string sessionId;      // 会话ID
    std::string senderId;       // 发送者ID
    std::string fileName;       // 原始文件名
    std::string mimeType;       // MIME类型
    FileType fileType;          // 文件类型
    size_t fileSize;            // 文件大小
    size_t uploadedSize;        // 已上传大小
    TransferStatus status;      // 传输状态
    
    // 分片信息
    std::vector<FileChunk> chunks;  // 分片列表
    size_t chunkSize;               // 分片大小（默认1MB）
    int totalChunks;                // 总分片数
    int uploadedChunks;             // 已上传分片数
    
    // 时间信息
    std::chrono::system_clock::time_point createdAt;   // 创建时间
    std::chrono::system_clock::time_point startedAt;   // 开始传输时间
    std::chrono::system_clock::time_point completedAt; // 完成时间
    
    // 存储路径
    std::string storagePath;        // 服务器存储路径
    std::string thumbnailPath;      // 缩略图路径（图片/视频）
    std::string compressedPath;     // 压缩版本路径
    
    // 元数据
    nlohmann::json metadata;        // 扩展元数据（图片尺寸、音频长度等）
    std::string errorMessage;       // 错误信息
    
    FileTransferInfo() : fileType(FileType::UNKNOWN), fileSize(0), uploadedSize(0), 
                        status(TransferStatus::PENDING), chunkSize(1024*1024), 
                        totalChunks(0), uploadedChunks(0), metadata(nlohmann::json::object()) {}
    
    // JSON序列化
    nlohmann::json toJson() const;
    static FileTransferInfo fromJson(const nlohmann::json& json);
    
    // 计算传输进度（百分比）
    double getProgress() const {
        if (fileSize == 0) return 0.0;
        return (static_cast<double>(uploadedSize) / fileSize) * 100.0;
    }
    
    // 估算剩余时间（秒）
    double estimateRemainingTime() const;
};

/**
 * @brief 文件传输进度回调函数类型
 */
using ProgressCallback = std::function<void(const std::string& fileId, double progress, TransferStatus status)>;

/**
 * @brief 文件传输服务
 * 
 * 负责处理聊天系统中的文件上传、下载、存储和多媒体处理
 */
class FileTransferService {
public:
    /**
     * @brief 构造函数
     * @param dbService 数据库服务
     * @param wsHandler WebSocket处理器
     * @param metricsService 监控服务
     */
    FileTransferService(std::shared_ptr<base::IDatabaseService> dbService,
                       std::shared_ptr<ChatWebSocketHandler> wsHandler,
                       std::shared_ptr<base::MetricsService> metricsService,
                       std::shared_ptr<base::ImageProcessingService> imageService = nullptr);

    /**
     * @brief 析构函数
     */
    ~FileTransferService();

    /**
     * @brief 初始化文件传输服务
     * @return 是否成功
     */
    bool initialize();

    /**
     * @brief 开始文件上传
     * @param sessionId 会话ID
     * @param senderId 发送者ID
     * @param fileName 文件名
     * @param fileSize 文件大小
     * @param mimeType MIME类型
     * @param chunkSize 分片大小（可选，默认1MB）
     * @return 文件传输ID，失败返回空字符串
     */
    std::string startFileUpload(const std::string& sessionId,
                               const std::string& senderId,
                               const std::string& fileName,
                               size_t fileSize,
                               const std::string& mimeType,
                               size_t chunkSize = 1024*1024);

    /**
     * @brief 上传文件分片
     * @param fileId 文件ID
     * @param chunkIndex 分片索引
     * @param chunkData 分片数据
     * @param checksum 分片校验和
     * @return 是否成功
     */
    bool uploadChunk(const std::string& fileId,
                    int chunkIndex,
                    const std::vector<uint8_t>& chunkData,
                    const std::string& checksum);

    /**
     * @brief 完成文件上传
     * @param fileId 文件ID
     * @return 是否成功
     */
    bool completeUpload(const std::string& fileId);

    /**
     * @brief 取消文件传输
     * @param fileId 文件ID
     * @return 是否成功
     */
    bool cancelTransfer(const std::string& fileId);

    /**
     * @brief 获取文件传输信息
     * @param fileId 文件ID
     * @return 传输信息，失败返回nullopt
     */
    std::optional<FileTransferInfo> getTransferInfo(const std::string& fileId);

    /**
     * @brief 获取用户的传输列表
     * @param userId 用户ID
     * @param limit 返回数量限制
     * @param offset 偏移量
     * @return 传输信息列表
     */
    std::vector<FileTransferInfo> getUserTransfers(const std::string& userId,
                                                   int limit = 50,
                                                   int offset = 0);

    /**
     * @brief 获取会话的文件列表
     * @param sessionId 会话ID
     * @param fileType 文件类型过滤（可选）
     * @param limit 返回数量限制
     * @param offset 偏移量
     * @return 文件信息列表
     */
    std::vector<FileTransferInfo> getSessionFiles(const std::string& sessionId,
                                                  std::optional<FileType> fileType = std::nullopt,
                                                  int limit = 50,
                                                  int offset = 0);

    /**
     * @brief 下载文件
     * @param fileId 文件ID
     * @param userId 请求用户ID（权限检查）
     * @return 文件数据，失败返回空vector
     */
    std::vector<uint8_t> downloadFile(const std::string& fileId, const std::string& userId);

    /**
     * @brief 获取文件缩略图
     * @param fileId 文件ID
     * @param userId 请求用户ID
     * @return 缩略图数据，失败返回空vector
     */
    std::vector<uint8_t> getThumbnail(const std::string& fileId, const std::string& userId);

    /**
     * @brief 删除文件
     * @param fileId 文件ID
     * @param userId 请求用户ID
     * @return 是否成功
     */
    bool deleteFile(const std::string& fileId, const std::string& userId);

    /**
     * @brief 设置进度回调
     * @param callback 进度回调函数
     */
    void setProgressCallback(ProgressCallback callback);

    /**
     * @brief 获取服务统计信息
     * @return 统计信息JSON
     */
    nlohmann::json getServiceStats() const;

    /**
     * @brief 清理过期的未完成传输
     * @param hoursBefore 清理多少小时前的记录
     * @return 清理的记录数
     */
    int cleanupExpiredTransfers(int hoursBefore = 24);

    /**
     * @brief 压缩图片
     * @param inputPath 输入文件路径
     * @param outputPath 输出文件路径
     * @param quality 压缩质量（1-100）
     * @param maxWidth 最大宽度（0表示不限制）
     * @param maxHeight 最大高度（0表示不限制）
     * @return 是否成功
     */
    bool compressImage(const std::string& inputPath,
                      const std::string& outputPath,
                      int quality = 85,
                      int maxWidth = 1920,
                      int maxHeight = 1080);

    /**
     * @brief 生成图片缩略图
     * @param inputPath 输入文件路径
     * @param outputPath 输出文件路径
     * @param width 缩略图宽度
     * @param height 缩略图高度
     * @return 是否成功
     */
    bool generateThumbnail(const std::string& inputPath,
                          const std::string& outputPath,
                          int width = 200,
                          int height = 200);

private:
    // 依赖服务
    std::shared_ptr<base::IDatabaseService> databaseService_;
    std::shared_ptr<ChatWebSocketHandler> webSocketHandler_;
    std::shared_ptr<base::MetricsService> metricsService_;
    std::shared_ptr<base::ImageProcessingService> imageProcessingService_;
    
    // 状态
    std::atomic<bool> initialized_;
    
    // 传输状态缓存
    mutable std::mutex transferCacheMutex_;
    std::unordered_map<std::string, FileTransferInfo> transferCache_;
    // uploadChunk 的“读取-校验-计数-写回”事务锁，防止并发分片上传丢失更新
    mutable std::mutex transferUpdateMutex_;
    std::chrono::steady_clock::time_point lastCacheUpdate_;
    
    // 进度回调
    ProgressCallback progressCallback_;
    mutable std::mutex callbackMutex_;
    
    // 存储配置
    std::string storageBasePath_;
    std::string tempPath_;
    size_t maxFileSize_;
    size_t maxChunkSize_;
    
    // 统计信息
    mutable std::atomic<int> totalTransfers_;
    mutable std::atomic<int> activeTransfers_;
    mutable std::atomic<size_t> totalBytesTransferred_;
    
    /**
     * @brief 创建数据库表
     * @return 是否成功
     */
    bool createTables();
    
    /**
     * @brief 生成唯一文件ID
     * @return 文件ID
     */
    std::string generateFileId();
    
    /**
     * @brief 确定文件类型
     * @param fileName 文件名
     * @param mimeType MIME类型
     * @return 文件类型
     */
    FileType determineFileType(const std::string& fileName, const std::string& mimeType);
    
    /**
     * @brief 创建存储目录
     * @param fileId 文件ID
     * @return 存储路径
     */
    std::string createStorageDirectory(const std::string& fileId);
    
    /**
     * @brief 验证文件分片
     * @param chunkData 分片数据
     * @param checksum 期望校验和
     * @return 是否验证通过
     */
    bool verifyChunk(const std::vector<uint8_t>& chunkData, const std::string& checksum);
    
    /**
     * @brief 计算数据校验和
     * @param data 数据
     * @return 校验和字符串
     */
    std::string calculateChecksum(const std::vector<uint8_t>& data);
    
    /**
     * @brief 合并文件分片
     * @param transferInfo 传输信息
     * @return 是否成功
     */
    bool mergeChunks(FileTransferInfo& transferInfo);
    
    /**
     * @brief 处理文件（压缩、生成缩略图等）
     * @param transferInfo 传输信息
     * @return 是否成功
     */
    bool processFile(FileTransferInfo& transferInfo);
    
    /**
     * @brief 发送进度通知
     * @param transferInfo 传输信息
     */
    void notifyProgress(const FileTransferInfo& transferInfo);
    
    /**
     * @brief 更新传输状态到数据库
     * @param transferInfo 传输信息
     * @return 是否成功
     */
    bool updateTransferStatus(const FileTransferInfo& transferInfo);
    
    /**
     * @brief 检查用户权限
     * @param fileId 文件ID
     * @param userId 用户ID
     * @return 是否有权限
     */
    bool checkUserPermission(const std::string& fileId, const std::string& userId);
};

} // namespace chat
