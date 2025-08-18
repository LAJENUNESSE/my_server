#pragma once

#include <string>
#include <vector>
#include <memory>
#include <optional>
#include <nlohmann/json.hpp>

namespace base {

/**
 * @brief 图像信息结构
 */
struct ImageInfo {
    int width = 0;           // 图像宽度
    int height = 0;          // 图像高度
    int channels = 0;        // 通道数 (1=灰度, 3=RGB, 4=RGBA)
    std::string format;      // 图像格式 (JPEG, PNG, etc.)
    size_t fileSize = 0;     // 文件大小(字节)
    double aspectRatio = 0.0; // 宽高比
};

/**
 * @brief 图像压缩配置
 */
struct ImageCompressionConfig {
    int quality = 85;        // 压缩质量 (1-100, JPEG)
    int maxWidth = 1920;     // 最大宽度
    int maxHeight = 1080;    // 最大高度
    bool preserveAspectRatio = true; // 保持宽高比
    std::string outputFormat = "JPEG"; // 输出格式
};

/**
 * @brief 缩略图生成配置
 */
struct ThumbnailConfig {
    int width = 200;         // 缩略图宽度
    int height = 200;        // 缩略图高度
    bool preserveAspectRatio = true; // 保持宽高比
    std::string outputFormat = "JPEG"; // 输出格式
    int quality = 80;        // 压缩质量
};

/**
 * @brief 图像处理结果
 */
struct ImageProcessingResult {
    bool success = false;
    std::string outputPath;
    ImageInfo originalInfo;
    ImageInfo processedInfo;
    double processingTimeMs = 0.0;
    std::string errorMessage;
};

/**
 * @brief 图像处理服务
 * 
 * 架构决策:
 * 1. 理由: 需要专门的图像处理能力来支持FileTransferService的多媒体功能扩展
 * 2. 备选方案评估: 直接在FileTransferService中实现会违反单一职责原则；
 *    使用外部图像处理库(OpenCV)过于重量级；STB库轻量且功能足够
 * 3. 上下文引用: 复用FileTransferService的文件路径管理，集成到文件上传流程
 */
class ImageProcessingService {
public:
    /**
     * @brief 构造函数
     */
    ImageProcessingService();

    /**
     * @brief 析构函数
     */
    ~ImageProcessingService() = default;

    // 禁止复制和移动
    ImageProcessingService(const ImageProcessingService&) = delete;
    ImageProcessingService& operator=(const ImageProcessingService&) = delete;
    ImageProcessingService(ImageProcessingService&&) = delete;
    ImageProcessingService& operator=(ImageProcessingService&&) = delete;

    /**
     * @brief 获取图像信息
     * @param imagePath 图像文件路径
     * @return 图像信息，失败时返回std::nullopt
     */
    std::optional<ImageInfo> getImageInfo(const std::string& imagePath);

    /**
     * @brief 压缩图像
     * @param inputPath 输入图像路径
     * @param outputPath 输出图像路径
     * @param config 压缩配置
     * @return 处理结果
     */
    ImageProcessingResult compressImage(const std::string& inputPath,
                                      const std::string& outputPath,
                                      const ImageCompressionConfig& config = {});

    /**
     * @brief 生成缩略图
     * @param inputPath 输入图像路径
     * @param outputPath 输出缩略图路径
     * @param config 缩略图配置
     * @return 处理结果
     */
    ImageProcessingResult generateThumbnail(const std::string& inputPath,
                                          const std::string& outputPath,
                                          const ThumbnailConfig& config = {});

    /**
     * @brief 批量生成缩略图
     * @param inputPaths 输入图像路径列表
     * @param outputDir 输出目录
     * @param config 缩略图配置
     * @return 处理结果列表
     */
    std::vector<ImageProcessingResult> generateThumbnailBatch(
        const std::vector<std::string>& inputPaths,
        const std::string& outputDir,
        const ThumbnailConfig& config = {});

    /**
     * @brief 转换图像格式
     * @param inputPath 输入图像路径
     * @param outputPath 输出图像路径
     * @param targetFormat 目标格式 ("JPEG", "PNG", "BMP", "TGA")
     * @param quality 质量参数 (仅对JPEG有效)
     * @return 处理结果
     */
    ImageProcessingResult convertFormat(const std::string& inputPath,
                                      const std::string& outputPath,
                                      const std::string& targetFormat,
                                      int quality = 85);

    /**
     * @brief 优化图像用于Web显示
     * @param inputPath 输入图像路径
     * @param outputPath 输出图像路径
     * @param maxFileSize 最大文件大小(字节)，0表示不限制
     * @return 处理结果
     */
    ImageProcessingResult optimizeForWeb(const std::string& inputPath,
                                       const std::string& outputPath,
                                       size_t maxFileSize = 0);

    /**
     * @brief 检查是否支持的图像格式
     * @param filepath 文件路径
     * @return 是否支持
     */
    bool isSupportedFormat(const std::string& filepath);

    /**
     * @brief 获取支持的图像格式列表
     * @return 支持的格式列表
     */
    std::vector<std::string> getSupportedFormats() const;

    /**
     * @brief 获取服务统计信息
     * @return 统计信息JSON
     */
    nlohmann::json getServiceStats() const;

private:
    /**
     * @brief 调整图像大小
     * @param imageData 图像数据
     * @param originalWidth 原始宽度
     * @param originalHeight 原始高度
     * @param channels 通道数
     * @param targetWidth 目标宽度
     * @param targetHeight 目标高度
     * @return 调整后的图像数据
     */
    std::vector<unsigned char> resizeImage(const unsigned char* imageData,
                                         int originalWidth, int originalHeight,
                                         int channels,
                                         int targetWidth, int targetHeight);

    /**
     * @brief 计算保持宽高比的目标尺寸
     * @param originalWidth 原始宽度
     * @param originalHeight 原始高度
     * @param maxWidth 最大宽度
     * @param maxHeight 最大高度
     * @return std::pair<目标宽度, 目标高度>
     */
    std::pair<int, int> calculateTargetSize(int originalWidth, int originalHeight,
                                          int maxWidth, int maxHeight);

    /**
     * @brief 获取文件扩展名
     * @param filepath 文件路径
     * @return 小写的扩展名
     */
    std::string getFileExtension(const std::string& filepath);

    /**
     * @brief 检测图像格式
     * @param data 图像数据
     * @param size 数据大小
     * @return 图像格式字符串
     */
    std::string detectImageFormat(const unsigned char* data, size_t size);

    // 统计信息
    mutable std::mutex statsMutex_;
    size_t processedImages_ = 0;
    size_t totalProcessingTimeMs_ = 0;
    size_t bytesProcessed_ = 0;
    size_t thumbnailsGenerated_ = 0;
    size_t compressionSavings_ = 0;  // 压缩节省的字节数
};

} // namespace base
