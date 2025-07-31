#pragma once

#include <string>
#include <unordered_map>
#include <memory>
#include <chrono>

/**
 * @brief HTTP处理性能优化器
 * 
 * 专注于真正有效的性能优化：
 * 1. 缓存常用响应头
 * 2. 优化字符串操作
 * 3. 减少内存拷贝
 * 4. 批量处理优化
 */
class HttpPerformanceOptimizer {
public:
    HttpPerformanceOptimizer();
    explicit HttpPerformanceOptimizer(size_t headerReserveSize);
    ~HttpPerformanceOptimizer() = default;

    /**
     * @brief 获取预构建的响应头
     * @param statusCode HTTP状态码
     * @param contentType 内容类型
     * @param contentLength 内容长度
     * @return 预构建的响应头字符串
     */
    std::string getOptimizedResponseHeader(int statusCode, 
                                         const std::string& contentType,
                                         size_t contentLength);

    /**
     * @brief 快速构建完整HTTP响应
     * @param statusCode HTTP状态码  
     * @param body 响应体
     * @param contentType 内容类型
     * @return 完整的HTTP响应字符串
     */
    std::string buildFastResponse(int statusCode,
                                const std::string& body,
                                const std::string& contentType = "text/html");

    /**
     * @brief 获取当前时间的HTTP格式字符串（缓存版本）
     * @return HTTP格式的日期时间字符串
     */
    const std::string& getCachedHttpDate();

    /**
     * @brief 获取性能统计信息
     */
    struct PerformanceStats {
        size_t cacheHits = 0;
        size_t cacheMisses = 0;
        double avgResponseBuildTimeMs = 0.0;
    };
    
    PerformanceStats getStats() const { return stats_; }

private:
    // 响应头预分配大小
    size_t headerReserveSize_;
    
    // 常用状态码的响应行缓存
    std::unordered_map<int, std::string> statusLineCache_;
    
    // HTTP日期字符串缓存（每秒更新一次）
    std::string cachedHttpDate_;
    std::chrono::time_point<std::chrono::system_clock> lastDateUpdate_;
    
    // 性能统计
    mutable PerformanceStats stats_;
    
    /**
     * @brief 初始化状态行缓存
     */
    void initializeStatusCache();
    
    /**
     * @brief 更新HTTP日期缓存
     */
    void updateHttpDateCache();
};
