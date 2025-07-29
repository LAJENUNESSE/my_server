#pragma once

#include <string>
#include <vector>
#include <memory>
#include <functional>
#include <unordered_set>
#include <chrono>
#include "HttpRequest.h"
#include "HttpResponse.h"

namespace net {

/**
 * @brief HTTP压缩算法枚举
 */
enum class CompressionAlgorithm {
    None,     // 不压缩
    Gzip,     // Gzip压缩
    Deflate   // Deflate压缩
};

/**
 * @brief 压缩统计信息
 */
struct CompressionStats {
    size_t originalSize = 0;      // 原始大小
    size_t compressedSize = 0;    // 压缩后大小
    double compressionRatio = 0.0; // 压缩比
    CompressionAlgorithm algorithm = CompressionAlgorithm::None;
    std::chrono::microseconds compressionTime{0}; // 压缩耗时
};

/**
 * @brief HTTP响应压缩中间件
 * 
 * 提供HTTP响应的自动压缩功能，支持Gzip和Deflate算法
 * 根据客户端Accept-Encoding头自动选择最优压缩算法
 */
class HttpCompressionMiddleware {
public:
    /**
     * @brief HTTP处理函数类型
     */
    using HttpHandler = std::function<void(const HttpRequest&, HttpResponse*)>;

    /**
     * @brief 构造函数
     * @param compressionLevel 压缩级别(1-9，默认6)
     * @param minSizeForCompression 最小压缩阈值(字节，默认1024)
     */
    explicit HttpCompressionMiddleware(
        int compressionLevel = 6,
        size_t minSizeForCompression = 1024
    );

    /**
     * @brief 析构函数
     */
    ~HttpCompressionMiddleware() = default;

    // 禁止拷贝和移动
    HttpCompressionMiddleware(const HttpCompressionMiddleware&) = delete;
    HttpCompressionMiddleware& operator=(const HttpCompressionMiddleware&) = delete;
    HttpCompressionMiddleware(HttpCompressionMiddleware&&) = delete;
    HttpCompressionMiddleware& operator=(HttpCompressionMiddleware&&) = delete;

    /**
     * @brief 包装HTTP处理函数，添加压缩功能
     * @param handler 原始处理函数
     * @return 包装后的处理函数
     */
    HttpHandler wrapHandler(HttpHandler handler);

    /**
     * @brief 手动压缩数据
     * @param data 原始数据
     * @param algorithm 压缩算法
     * @return 压缩后的数据，失败时返回空vector
     */
    std::vector<uint8_t> compressData(
        const std::string& data,
        CompressionAlgorithm algorithm
    );

    /**
     * @brief 添加可压缩的MIME类型
     * @param mimeType MIME类型
     */
    void addCompressibleMimeType(const std::string& mimeType);

    /**
     * @brief 设置压缩级别
     * @param level 压缩级别(1-9)
     */
    void setCompressionLevel(int level);

    /**
     * @brief 设置最小压缩阈值
     * @param size 最小字节数
     */
    void setMinSizeForCompression(size_t size);

    /**
     * @brief 获取压缩统计信息
     * @return 压缩统计
     */
    CompressionStats getLastCompressionStats() const;

private:
    /**
     * @brief 解析客户端Accept-Encoding头
     * @param acceptEncoding Accept-Encoding头的值
     * @return 最佳压缩算法
     */
    CompressionAlgorithm negotiateCompression(const std::string& acceptEncoding);

    /**
     * @brief 检查MIME类型是否可压缩
     * @param contentType Content-Type头的值
     * @return 是否可压缩
     */
    bool isCompressibleMimeType(const std::string& contentType);

    /**
     * @brief 执行Gzip压缩
     * @param data 原始数据
     * @return 压缩后的数据
     */
    std::vector<uint8_t> compressGzip(const std::string& data);

    /**
     * @brief 执行Deflate压缩
     * @param data 原始数据
     * @return 压缩后的数据
     */
    std::vector<uint8_t> compressDeflate(const std::string& data);

    /**
     * @brief 转换压缩算法为字符串
     * @param algorithm 压缩算法
     * @return 算法名称
     */
    std::string algorithmToString(CompressionAlgorithm algorithm);

private:
    int compressionLevel_;                           // 压缩级别
    size_t minSizeForCompression_;                  // 最小压缩阈值
    std::unordered_set<std::string> compressibleMimeTypes_; // 可压缩的MIME类型
    mutable CompressionStats lastStats_;            // 最后一次压缩统计
};

} // namespace net