#include "Middleware.h"
#include "http/HttpRequest.h"
#include "http/HttpResponse.h"
#include <algorithm>
#include <sstream>
#include <iomanip>
#include <iostream>

namespace middleware {

// MiddlewareContext实现
void MiddlewareContext::setData(const std::string& key, const std::string& value) {
    data_[key] = value;
}

std::string MiddlewareContext::getData(const std::string& key, const std::string& defaultValue) const {
    auto it = data_.find(key);
    return (it != data_.end()) ? it->second : defaultValue;
}

bool MiddlewareContext::hasData(const std::string& key) const {
    return data_.find(key) != data_.end();
}

void MiddlewareContext::removeData(const std::string& key) {
    data_.erase(key);
}

void MiddlewareContext::clearData() {
    data_.clear();
}

std::vector<std::string> MiddlewareContext::getAllKeys() const {
    std::vector<std::string> keys;
    for (const auto& pair : data_) {
        keys.push_back(pair.first);
    }
    return keys;
}

// CorsMiddleware 实现
CorsMiddleware::CorsMiddleware(
    const std::vector<std::string>& allowedOrigins,
    const std::vector<std::string>& allowedMethods,
    const std::vector<std::string>& allowedHeaders,
    bool allowCredentials,
    int maxAge
) : BaseMiddleware("CORS", 10),
    allowedOrigins_(allowedOrigins),
    allowedMethods_(allowedMethods),
    allowedHeaders_(allowedHeaders),
    allowCredentials_(allowCredentials),
    maxAge_(maxAge) {}

MiddlewareResult CorsMiddleware::execute(
    const HttpRequest& request,
    HttpResponse& response,
    MiddlewareContext& context
) {
    // 获取请求的Origin头
    std::string origin = request.getHeader("Origin");
    
    // 检查Origin是否被允许
    if (!origin.empty() && isOriginAllowed(origin)) {
        response.setHeader("Access-Control-Allow-Origin", origin);
    } else if (allowedOrigins_.size() == 1 && allowedOrigins_[0] == "*") {
        response.setHeader("Access-Control-Allow-Origin", "*");
    }
    
    // 设置允许的方法
    response.setHeader("Access-Control-Allow-Methods", joinStrings(allowedMethods_, ", "));
    
    // 设置允许的头部
    response.setHeader("Access-Control-Allow-Headers", joinStrings(allowedHeaders_, ", "));
    
    // 设置是否允许凭证
    if (allowCredentials_) {
        response.setHeader("Access-Control-Allow-Credentials", "true");
    }
    
    // 设置预检请求缓存时间
    response.setHeader("Access-Control-Max-Age", std::to_string(maxAge_));
    
    // 处理预检请求
    if (request.getMethod() == "OPTIONS") {
        response.setStatusCode(200);
        response.setBody("");
        return MiddlewareResult::STOP;
    }
    
    return MiddlewareResult::CONTINUE;
}

std::string CorsMiddleware::joinStrings(const std::vector<std::string>& strings, const std::string& delimiter) const {
    std::string result;
    for (size_t i = 0; i < strings.size(); ++i) {
        if (i > 0) result += delimiter;
        result += strings[i];
    }
    return result;
}

bool CorsMiddleware::isOriginAllowed(const std::string& origin) const {
    for (const auto& allowedOrigin : allowedOrigins_) {
        if (allowedOrigin == "*" || allowedOrigin == origin) {
            return true;
        }
    }
    return false;
}

// LoggingMiddleware 实现
LoggingMiddleware::LoggingMiddleware(
    bool logRequestBody,
    bool logResponseBody,
    size_t maxBodyLogSize
) : BaseMiddleware("Logging", 1),
    logRequestBody_(logRequestBody),
    logResponseBody_(logResponseBody),
    maxBodyLogSize_(maxBodyLogSize) {}

MiddlewareResult LoggingMiddleware::execute(
    const HttpRequest& request,
    HttpResponse& response,
    MiddlewareContext& context
) {
    // 记录请求开始时间
    context.setData("request_start_time", std::to_string(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()
        ).count()
    ));
    
    // 构建请求日志
    std::ostringstream logStream;
    logStream << "[" << getCurrentTimestamp() << "] ";
    logStream << request.getMethod() << " " << request.getPath();
    
    // 记录查询参数
    auto query = request.getHeader("Query-String");
    if (!query.empty()) {
        logStream << "?" << query;
    }
    
    // 记录客户端信息
    std::string userAgent = request.getHeader("User-Agent");
    if (!userAgent.empty()) {
        logStream << " - UA: " << truncateString(userAgent, 100);
    }
    
    // 记录请求体（如果启用）
    if (logRequestBody_ && !request.getBody().empty()) {
        logStream << " - Body: " << truncateString(request.getBody(), maxBodyLogSize_);
    }
    
    std::cout << logStream.str() << std::endl;
    
    return MiddlewareResult::CONTINUE;
}

std::string LoggingMiddleware::getCurrentTimestamp() const {
    auto now = std::chrono::system_clock::now();
    auto time_t = std::chrono::system_clock::to_time_t(now);
    
    std::ostringstream oss;
    oss << std::put_time(std::localtime(&time_t), "%Y-%m-%d %H:%M:%S");
    return oss.str();
}

std::string LoggingMiddleware::truncateString(const std::string& str, size_t maxLength) const {
    if (str.length() <= maxLength) {
        return str;
    }
    return str.substr(0, maxLength - 3) + "...";
}

// AuthMiddleware 实现
AuthMiddleware::AuthMiddleware(
    const std::vector<std::string>& protectedPaths,
    const std::string& authHeader
) : BaseMiddleware("Authentication", 20),
    protectedPaths_(protectedPaths),
    authHeader_(authHeader) {}

MiddlewareResult AuthMiddleware::execute(
    const HttpRequest& request,
    HttpResponse& response,
    MiddlewareContext& context
) {
    std::string path = request.getPath();
    
    // 检查路径是否需要认证
    if (!isPathProtected(path) || isPathExcluded(path)) {
        return MiddlewareResult::CONTINUE;
    }
    
    // 获取认证头
    std::string authHeaderValue = request.getHeader(authHeader_);
    if (authHeaderValue.empty()) {
        response.setStatusCode(401);
        response.setHeader("Content-Type", "application/json");
        response.setBody(R"({"error": "Missing authorization header"})");
        return MiddlewareResult::STOP;
    }
    
    // 提取token（假设格式为 "Bearer <token>"）
    std::string token;
    if (authHeaderValue.substr(0, 7) == "Bearer ") {
        token = authHeaderValue.substr(7);
    } else {
        token = authHeaderValue;
    }
    
    // 验证token
    if (tokenValidator_ && !tokenValidator_(token)) {
        response.setStatusCode(403);
        response.setHeader("Content-Type", "application/json");
        response.setBody(R"({"error": "Invalid or expired token"})");
        return MiddlewareResult::STOP;
    }
    
    // 将认证信息添加到上下文
    context.setData("authenticated", "true");
    context.setData("auth_token", token);
    
    return MiddlewareResult::CONTINUE;
}

bool AuthMiddleware::isPathProtected(const std::string& path) const {
    if (protectedPaths_.empty()) {
        return false; // 如果没有设置保护路径，则不保护任何路径
    }
    
    for (const auto& pattern : protectedPaths_) {
        if (matchesPattern(path, pattern)) {
            return true;
        }
    }
    return false;
}

bool AuthMiddleware::isPathExcluded(const std::string& path) const {
    for (const auto& pattern : excludedPaths_) {
        if (matchesPattern(path, pattern)) {
            return true;
        }
    }
    return false;
}

bool AuthMiddleware::matchesPattern(const std::string& path, const std::string& pattern) const {
    // 简单的模式匹配，支持通配符 *
    if (pattern == "*") {
        return true;
    }
    
    if (pattern.back() == '*') {
        std::string prefix = pattern.substr(0, pattern.length() - 1);
        return path.substr(0, prefix.length()) == prefix;
    }
    
    return path == pattern;
}

// RateLimitMiddleware 实现
RateLimitMiddleware::RateLimitMiddleware(
    int maxRequests,
    std::chrono::seconds windowSize
) : BaseMiddleware("RateLimit", 5),
    maxRequests_(maxRequests),
    windowSize_(windowSize) {}

MiddlewareResult RateLimitMiddleware::execute(
    const HttpRequest& request,
    HttpResponse& response,
    MiddlewareContext& context
) {
    std::string clientId = getClientIdentifier(request);
    auto now = std::chrono::steady_clock::now();
    
    // 清理过期条目
    cleanupExpiredEntries();
    
    // 获取或创建客户端信息
    auto& clientInfo = clients_[clientId];
    
    // 检查是否需要重置窗口
    if (now - clientInfo.windowStart >= windowSize_) {
        clientInfo.requestCount = 0;
        clientInfo.windowStart = now;
    }
    
    // 检查是否超过限制
    if (clientInfo.requestCount >= maxRequests_) {
        response.setStatusCode(429); // Too Many Requests
        response.setHeader("Content-Type", "application/json");
        response.setHeader("X-RateLimit-Limit", std::to_string(maxRequests_));
        response.setHeader("X-RateLimit-Remaining", "0");
        
        auto resetTime = clientInfo.windowStart + windowSize_;
        auto resetSeconds = std::chrono::duration_cast<std::chrono::seconds>(
            resetTime - now
        ).count();
        response.setHeader("X-RateLimit-Reset", std::to_string(resetSeconds));
        
        response.setBody(R"({"error": "Rate limit exceeded"})");
        return MiddlewareResult::STOP;
    }
    
    // 增加请求计数
    clientInfo.requestCount++;
    
    // 设置响应头
    response.setHeader("X-RateLimit-Limit", std::to_string(maxRequests_));
    response.setHeader("X-RateLimit-Remaining", 
                      std::to_string(maxRequests_ - clientInfo.requestCount));
    
    return MiddlewareResult::CONTINUE;
}

std::string RateLimitMiddleware::getClientIdentifier(const HttpRequest& request) const {
    // 优先使用 X-Forwarded-For，否则使用 X-Real-IP，最后使用远程地址
    std::string forwardedFor = request.getHeader("X-Forwarded-For");
    if (!forwardedFor.empty()) {
        // X-Forwarded-For 可能包含多个IP，取第一个
        size_t commaPos = forwardedFor.find(',');
        return (commaPos != std::string::npos) ? 
               forwardedFor.substr(0, commaPos) : forwardedFor;
    }
    
    std::string realIp = request.getHeader("X-Real-IP");
    if (!realIp.empty()) {
        return realIp;
    }
    
    // 如果都没有，使用一个默认标识符
    return "unknown";
}

void RateLimitMiddleware::cleanupExpiredEntries() {
    auto now = std::chrono::steady_clock::now();
    
    for (auto it = clients_.begin(); it != clients_.end();) {
        if (now - it->second.windowStart >= windowSize_) {
            it = clients_.erase(it);
        } else {
            ++it;
        }
    }
}

// CompressionMiddleware 实现
CompressionMiddleware::CompressionMiddleware(
    const std::vector<std::string>& supportedEncodings,
    size_t minCompressionSize,
    const std::vector<std::string>& compressibleTypes
) : BaseMiddleware("Compression", 90),
    supportedEncodings_(supportedEncodings),
    minCompressionSize_(minCompressionSize),
    compressibleTypes_(compressibleTypes) {}

MiddlewareResult CompressionMiddleware::execute(
    const HttpRequest& request,
    HttpResponse& response,
    MiddlewareContext& context
) {
    // 获取客户端支持的编码
    std::string acceptEncoding = request.getHeader("Accept-Encoding");
    if (acceptEncoding.empty()) {
        return MiddlewareResult::CONTINUE;
    }
    
    // 选择最佳编码
    std::string bestEncoding = selectBestEncoding(acceptEncoding);
    if (bestEncoding.empty()) {
        return MiddlewareResult::CONTINUE;
    }
    
    // 标记需要压缩，在响应处理后执行
    context.setData("compression_encoding", bestEncoding);
    context.setData("compression_enabled", "true");
    
    return MiddlewareResult::CONTINUE;
}

std::string CompressionMiddleware::selectBestEncoding(const std::string& acceptEncoding) const {
    // 简单的编码选择逻辑
    for (const auto& encoding : supportedEncodings_) {
        if (acceptEncoding.find(encoding) != std::string::npos) {
            return encoding;
        }
    }
    return "";
}

bool CompressionMiddleware::isContentTypeCompressible(const std::string& contentType) const {
    for (const auto& type : compressibleTypes_) {
        if (contentType.find(type) != std::string::npos) {
            return true;
        }
    }
    return false;
}

std::string CompressionMiddleware::compressContent(const std::string& content, const std::string& encoding) const {
    // 这里应该实现真正的压缩逻辑
    // 为了演示，我们只是添加一个前缀
    return "[COMPRESSED:" + encoding + "]" + content;
}

// MiddlewareManager 实现
MiddlewareManager::MiddlewareManager() : sorted_(false) {}

void MiddlewareManager::addMiddleware(std::unique_ptr<IMiddleware> middleware) {
    middlewares_.push_back(std::move(middleware));
    sorted_ = false;
}

void MiddlewareManager::addCorsMiddleware(
    const std::vector<std::string>& allowedOrigins,
    const std::vector<std::string>& allowedMethods
) {
    auto middleware = std::make_unique<CorsMiddleware>(allowedOrigins, allowedMethods);
    addMiddleware(std::move(middleware));
}

void MiddlewareManager::addLoggingMiddleware(bool logRequestBody, bool logResponseBody) {
    auto middleware = std::make_unique<LoggingMiddleware>(logRequestBody, logResponseBody);
    addMiddleware(std::move(middleware));
}

void MiddlewareManager::addAuthMiddleware(const std::vector<std::string>& protectedPaths) {
    auto middleware = std::make_unique<AuthMiddleware>(protectedPaths);
    addMiddleware(std::move(middleware));
}

void MiddlewareManager::addRateLimitMiddleware(int maxRequests, std::chrono::seconds windowSize) {
    auto middleware = std::make_unique<RateLimitMiddleware>(maxRequests, windowSize);
    addMiddleware(std::move(middleware));
}

void MiddlewareManager::addCompressionMiddleware() {
    auto middleware = std::make_unique<CompressionMiddleware>();
    addMiddleware(std::move(middleware));
}

MiddlewareResult MiddlewareManager::executeAll(
    const HttpRequest& request,
    HttpResponse& response,
    MiddlewareContext& context
) {
    if (!sorted_) {
        sortMiddlewares();
    }
    
    for (const auto& middleware : middlewares_) {
        MiddlewareResult result = middleware->execute(request, response, context);
        
        switch (result) {
            case MiddlewareResult::CONTINUE:
                continue;
            case MiddlewareResult::SKIP_REMAINING:
                return MiddlewareResult::SKIP_REMAINING;
            case MiddlewareResult::STOP:
                return MiddlewareResult::STOP;
        }
    }
    
    return MiddlewareResult::CONTINUE;
}

std::vector<std::string> MiddlewareManager::getMiddlewareNames() const {
    std::vector<std::string> names;
    for (const auto& middleware : middlewares_) {
        names.push_back(middleware->getName());
    }
    return names;
}

void MiddlewareManager::clear() {
    middlewares_.clear();
    sorted_ = false;
}

void MiddlewareManager::sortMiddlewares() {
    std::sort(middlewares_.begin(), middlewares_.end(),
        [](const std::unique_ptr<IMiddleware>& a, const std::unique_ptr<IMiddleware>& b) {
            return a->getPriority() < b->getPriority();
        });
    sorted_ = true;
}

// MiddlewareFactory 实现
std::unique_ptr<IMiddleware> MiddlewareFactory::createCorsMiddleware(
    const std::vector<std::string>& allowedOrigins
) {
    return std::make_unique<CorsMiddleware>(allowedOrigins);
}

std::unique_ptr<IMiddleware> MiddlewareFactory::createLoggingMiddleware(bool logRequestBody) {
    return std::make_unique<LoggingMiddleware>(logRequestBody);
}

std::unique_ptr<IMiddleware> MiddlewareFactory::createAuthMiddleware(
    const std::vector<std::string>& protectedPaths
) {
    return std::make_unique<AuthMiddleware>(protectedPaths);
}

std::unique_ptr<IMiddleware> MiddlewareFactory::createRateLimitMiddleware(int maxRequests) {
    return std::make_unique<RateLimitMiddleware>(maxRequests);
}

std::unique_ptr<IMiddleware> MiddlewareFactory::createCompressionMiddleware() {
    return std::make_unique<CompressionMiddleware>();
}

} // namespace middleware
