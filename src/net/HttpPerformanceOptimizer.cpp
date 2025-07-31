#include "HttpPerformanceOptimizer.h"
#include <sstream>
#include <ctime>
#include <iomanip>

HttpPerformanceOptimizer::HttpPerformanceOptimizer(size_t headerReserveSize)
    : headerReserveSize_(headerReserveSize)
{
    initializeStatusCache();
    updateHttpDateCache();
}

// Provide a default constructor for backward compatibility
HttpPerformanceOptimizer::HttpPerformanceOptimizer()
    : headerReserveSize_(256)
{
    initializeStatusCache();
    updateHttpDateCache();
}

void HttpPerformanceOptimizer::initializeStatusCache() {
    // 预缓存常用的HTTP状态行
    statusLineCache_[200] = "HTTP/1.1 200 OK\r\n";
    statusLineCache_[201] = "HTTP/1.1 201 Created\r\n";
    statusLineCache_[204] = "HTTP/1.1 204 No Content\r\n";
    statusLineCache_[400] = "HTTP/1.1 400 Bad Request\r\n";
    statusLineCache_[401] = "HTTP/1.1 401 Unauthorized\r\n";
    statusLineCache_[403] = "HTTP/1.1 403 Forbidden\r\n";
    statusLineCache_[404] = "HTTP/1.1 404 Not Found\r\n";
    statusLineCache_[500] = "HTTP/1.1 500 Internal Server Error\r\n";
    statusLineCache_[502] = "HTTP/1.1 502 Bad Gateway\r\n";
    statusLineCache_[503] = "HTTP/1.1 503 Service Unavailable\r\n";
}

std::string HttpPerformanceOptimizer::getOptimizedResponseHeader(int statusCode, 
                                                               const std::string& contentType,
                                                               size_t contentLength) {
    auto start = std::chrono::high_resolution_clock::now();
    
    std::string response;
    // 预分配合理的空间，可配置或根据内容长度动态调整
    response.reserve(headerReserveSize_ + contentType.length() + 32); // 32 for other headers
    
    // 使用缓存的状态行
    auto it = statusLineCache_.find(statusCode);
    if (it != statusLineCache_.end()) {
        response += it->second;
        stats_.cacheHits++;
    } else {
        // 未缓存的状态码，动态构建
        response += "HTTP/1.1 " + std::to_string(statusCode) + "\r\n";
        stats_.cacheMisses++;
    }
    
    // 添加基本响应头
    response += "Content-Type: " + contentType + "\r\n";
    response += "Content-Length: " + std::to_string(contentLength) + "\r\n";
    response += "Date: " + getCachedHttpDate() + "\r\n";
    response += "Server: MyServer/2.0\r\n";
    response += "Connection: keep-alive\r\n";
    response += "\r\n";
    
    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    stats_.avgResponseBuildTimeMs = duration.count() / 1000.0;
    
    return response;
}

std::string HttpPerformanceOptimizer::buildFastResponse(int statusCode,
                                                      const std::string& body,
                                                      const std::string& contentType) {
    std::string header = getOptimizedResponseHeader(statusCode, contentType, body.length());
    
    // 预分配精确的空间以避免重新分配
    std::string response;
    response.reserve(header.length() + body.length());
    
    response += header;
    response += body;
    
    return response;
}

const std::string& HttpPerformanceOptimizer::getCachedHttpDate() {
    auto now = std::chrono::system_clock::now();
    
    // 每秒更新一次日期缓存（HTTP日期精度到秒）
    if (now - lastDateUpdate_ >= std::chrono::seconds(1)) {
        updateHttpDateCache();
        lastDateUpdate_ = now;
    }
    
    return cachedHttpDate_;
}

void HttpPerformanceOptimizer::updateHttpDateCache() {
    auto now = std::chrono::system_clock::now();
    auto time_t = std::chrono::system_clock::to_time_t(now);
    
    std::stringstream ss;
    ss << std::put_time(std::gmtime(&time_t), "%a, %d %b %Y %H:%M:%S GMT");
    cachedHttpDate_ = ss.str();
}
