#include "HttpCompressionMiddleware.h"
#include <zlib.h>
#include <spdlog/spdlog.h>
#include <algorithm>
#include <chrono>
#include <sstream>

namespace net {

HttpCompressionMiddleware::HttpCompressionMiddleware(
    int compressionLevel,
    size_t minSizeForCompression
) : compressionLevel_(std::clamp(compressionLevel, 1, 9))
  , minSizeForCompression_(minSizeForCompression) {
    
    // 默认可压缩的MIME类型
    compressibleMimeTypes_ = {
        "text/html",
        "text/css",
        "text/javascript",
        "text/plain",
        "text/xml",
        "application/json",
        "application/javascript",
        "application/xml",
        "application/rss+xml",
        "application/atom+xml",
        "image/svg+xml"
    };

    spdlog::debug("HttpCompressionMiddleware initialized with level {} and min size {}",
                  compressionLevel_, minSizeForCompression_);
}

HttpCompressionMiddleware::HttpHandler HttpCompressionMiddleware::wrapHandler(HttpHandler handler) {
    return [this, handler](const HttpRequest& request, HttpResponse* response) {
        // 执行原始处理器
        handler(request, response);
        
        // 检查是否需要压缩
        std::string acceptEncoding = request.getHeader("Accept-Encoding");
        if (acceptEncoding.empty()) {
            return; // 客户端不支持压缩
        }
        
        // 检查响应体大小
        const std::string& body = response->body();
        if (body.size() < minSizeForCompression_) {
            return; // 响应体太小，不值得压缩
        }
        
        // 检查Content-Type是否可压缩
        std::string contentType = response->getHeader("Content-Type");
        if (!isCompressibleMimeType(contentType)) {
            return; // MIME类型不适合压缩
        }
        
        // 协商压缩算法
        CompressionAlgorithm algorithm = negotiateCompression(acceptEncoding);
        if (algorithm == CompressionAlgorithm::None) {
            return; // 没有合适的压缩算法
        }
        
        // 执行压缩
        auto start = std::chrono::steady_clock::now();
        std::vector<uint8_t> compressedData = compressData(body, algorithm);
        auto end = std::chrono::steady_clock::now();
        
        if (compressedData.empty()) {
            spdlog::warn("Failed to compress response body");
            return;
        }
        
        // 更新统计信息
        lastStats_.originalSize = body.size();
        lastStats_.compressedSize = compressedData.size();
        lastStats_.compressionRatio = static_cast<double>(lastStats_.compressedSize) / lastStats_.originalSize;
        lastStats_.algorithm = algorithm;
        lastStats_.compressionTime = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
        
        // 只有在压缩效果显著时才使用压缩结果
        if (lastStats_.compressionRatio < 0.9) { // 至少减少10%
            // 更新响应
            std::string compressedBody(compressedData.begin(), compressedData.end());
            response->setBody(compressedBody);
            response->addHeader("Content-Encoding", algorithmToString(algorithm));
            response->addHeader("Content-Length", std::to_string(compressedData.size()));
            
            spdlog::debug("Response compressed: {} -> {} bytes (ratio: {:.2f}, algorithm: {}, time: {}μs)",
                         lastStats_.originalSize, lastStats_.compressedSize, 
                         lastStats_.compressionRatio, algorithmToString(algorithm),
                         lastStats_.compressionTime.count());
        }
    };
}

std::vector<uint8_t> HttpCompressionMiddleware::compressData(
    const std::string& data,
    CompressionAlgorithm algorithm
) {
    switch (algorithm) {
        case CompressionAlgorithm::Gzip:
            return compressGzip(data);
        case CompressionAlgorithm::Deflate:
            return compressDeflate(data);
        default:
            return {};
    }
}

CompressionAlgorithm HttpCompressionMiddleware::negotiateCompression(const std::string& acceptEncoding) {
    // 简化的内容协商，优先选择gzip
    std::string encoding = acceptEncoding;
    std::transform(encoding.begin(), encoding.end(), encoding.begin(), ::tolower);
    
    if (encoding.find("gzip") != std::string::npos) {
        return CompressionAlgorithm::Gzip;
    }
    if (encoding.find("deflate") != std::string::npos) {
        return CompressionAlgorithm::Deflate;
    }
    
    return CompressionAlgorithm::None;
}

bool HttpCompressionMiddleware::isCompressibleMimeType(const std::string& contentType) {
    if (contentType.empty()) {
        return false;
    }
    
    // 提取主要的MIME类型（忽略参数）
    size_t semicolonPos = contentType.find(';');
    std::string mimeType = contentType.substr(0, semicolonPos);
    
    // 转换为小写
    std::transform(mimeType.begin(), mimeType.end(), mimeType.begin(), ::tolower);
    
    return compressibleMimeTypes_.find(mimeType) != compressibleMimeTypes_.end();
}

std::vector<uint8_t> HttpCompressionMiddleware::compressGzip(const std::string& data) {
    z_stream zs;
    memset(&zs, 0, sizeof(zs));
    
    // 初始化gzip压缩（windowBits = 15 + 16 表示gzip格式）
    if (deflateInit2(&zs, compressionLevel_, Z_DEFLATED, 15 + 16, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
        return {};
    }
    
    zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(data.data()));
    zs.avail_in = data.size();
    
    std::vector<uint8_t> result;
    result.reserve(data.size() / 2); // 预估压缩后大小
    
    int ret;
    char outbuffer[32768];
    do {
        zs.next_out = reinterpret_cast<Bytef*>(outbuffer);
        zs.avail_out = sizeof(outbuffer);
        
        ret = deflate(&zs, Z_FINISH);
        
        if (result.size() < zs.total_out) {
            result.insert(result.end(),
                         outbuffer,
                         outbuffer + zs.total_out - result.size());
        }
    } while (ret == Z_OK);
    
    deflateEnd(&zs);
    
    if (ret != Z_STREAM_END) {
        return {}; // 压缩失败
    }
    
    return result;
}

std::vector<uint8_t> HttpCompressionMiddleware::compressDeflate(const std::string& data) {
    z_stream zs;
    memset(&zs, 0, sizeof(zs));
    
    // 初始化deflate压缩（windowBits = 15 表示deflate格式）
    if (deflateInit2(&zs, compressionLevel_, Z_DEFLATED, 15, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
        return {};
    }
    
    zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(data.data()));
    zs.avail_in = data.size();
    
    std::vector<uint8_t> result;
    result.reserve(data.size() / 2);
    
    int ret;
    char outbuffer[32768];
    do {
        zs.next_out = reinterpret_cast<Bytef*>(outbuffer);
        zs.avail_out = sizeof(outbuffer);
        
        ret = deflate(&zs, Z_FINISH);
        
        if (result.size() < zs.total_out) {
            result.insert(result.end(),
                         outbuffer,
                         outbuffer + zs.total_out - result.size());
        }
    } while (ret == Z_OK);
    
    deflateEnd(&zs);
    
    if (ret != Z_STREAM_END) {
        return {};
    }
    
    return result;
}

std::string HttpCompressionMiddleware::algorithmToString(CompressionAlgorithm algorithm) {
    switch (algorithm) {
        case CompressionAlgorithm::Gzip:
            return "gzip";
        case CompressionAlgorithm::Deflate:
            return "deflate";
        default:
            return "identity";
    }
}

void HttpCompressionMiddleware::addCompressibleMimeType(const std::string& mimeType) {
    std::string lowercaseMimeType = mimeType;
    std::transform(lowercaseMimeType.begin(), lowercaseMimeType.end(), 
                   lowercaseMimeType.begin(), ::tolower);
    compressibleMimeTypes_.insert(lowercaseMimeType);
}

void HttpCompressionMiddleware::setCompressionLevel(int level) {
    compressionLevel_ = std::clamp(level, 1, 9);
}

void HttpCompressionMiddleware::setMinSizeForCompression(size_t size) {
    minSizeForCompression_ = size;
}

CompressionStats HttpCompressionMiddleware::getLastCompressionStats() const {
    return lastStats_;
}

} // namespace net
