#pragma once

#include <functional>
#include <vector>
#include <memory>
#include <string>
#include <unordered_map>
#include <chrono>

// 前向声明
class HttpRequest;
class HttpResponse;

namespace middleware {

// 中间件执行上下文
class MiddlewareContext {
private:
    std::unordered_map<std::string, std::string> data_;
    
public:
    // 设置和获取上下文数据
    void setData(const std::string& key, const std::string& value) {
        data_[key] = value;
    }
    
    std::string getData(const std::string& key, const std::string& defaultValue = "") const {
        auto it = data_.find(key);
        return (it != data_.end()) ? it->second : defaultValue;
    }
    
    bool hasData(const std::string& key) const {
        return data_.find(key) != data_.end();
    }
    
    void removeData(const std::string& key) {
        data_.erase(key);
    }
    
    void clearData() {
        data_.clear();
    }
    
    // 获取所有数据键
    std::vector<std::string> getAllKeys() const {
        std::vector<std::string> keys;
        for (const auto& [key, value] : data_) {
            keys.push_back(key);
        }
        return keys;
    }
};

// 中间件处理结果
enum class MiddlewareResult {
    CONTINUE,    // 继续执行下一个中间件
    SKIP_REMAINING, // 跳过剩余中间件，直接执行处理函数
    STOP         // 停止执行，直接返回响应
};

// 中间件接口
class IMiddleware {
public:
    virtual ~IMiddleware() = default;
    
    // 执行中间件逻辑
    virtual MiddlewareResult execute(
        const HttpRequest& request,
        HttpResponse& response,
        MiddlewareContext& context
    ) = 0;
    
    // 获取中间件名称
    virtual std::string getName() const = 0;
    
    // 获取中间件优先级（数字越小优先级越高）
    virtual int getPriority() const { return 100; }
};

// 基础中间件抽象类
class BaseMiddleware : public IMiddleware {
protected:
    std::string name_;
    int priority_;
    
public:
    BaseMiddleware(const std::string& name, int priority = 100) 
        : name_(name), priority_(priority) {}
    
    std::string getName() const override { return name_; }
    int getPriority() const override { return priority_; }
};

// CORS中间件
class CorsMiddleware : public BaseMiddleware {
private:
    std::vector<std::string> allowedOrigins_;
    std::vector<std::string> allowedMethods_;
    std::vector<std::string> allowedHeaders_;
    bool allowCredentials_;
    int maxAge_;
    
public:
    CorsMiddleware(
        const std::vector<std::string>& allowedOrigins = {"*"},
        const std::vector<std::string>& allowedMethods = {"GET", "POST", "PUT", "DELETE", "OPTIONS"},
        const std::vector<std::string>& allowedHeaders = {"Content-Type", "Authorization"},
        bool allowCredentials = false,
        int maxAge = 86400
    );
    
    MiddlewareResult execute(
        const HttpRequest& request,
        HttpResponse& response,
        MiddlewareContext& context
    ) override;
    
private:
    std::string joinStrings(const std::vector<std::string>& strings, const std::string& delimiter) const;
    bool isOriginAllowed(const std::string& origin) const;
};

// 日志中间件
class LoggingMiddleware : public BaseMiddleware {
private:
    bool logRequestBody_;
    bool logResponseBody_;
    size_t maxBodyLogSize_;
    
public:
    LoggingMiddleware(
        bool logRequestBody = false,
        bool logResponseBody = false,
        size_t maxBodyLogSize = 1024
    );
    
    MiddlewareResult execute(
        const HttpRequest& request,
        HttpResponse& response,
        MiddlewareContext& context
    ) override;
    
private:
    std::string getCurrentTimestamp() const;
    std::string truncateString(const std::string& str, size_t maxLength) const;
};

// 认证中间件
class AuthMiddleware : public BaseMiddleware {
private:
    std::vector<std::string> protectedPaths_;
    std::vector<std::string> excludedPaths_;
    std::string authHeader_;
    std::function<bool(const std::string&)> tokenValidator_;
    
public:
    AuthMiddleware(
        const std::vector<std::string>& protectedPaths = {},
        const std::string& authHeader = "Authorization"
    );
    
    // 设置token验证函数
    void setTokenValidator(std::function<bool(const std::string&)> validator) {
        tokenValidator_ = validator;
    }
    
    // 添加保护路径
    void addProtectedPath(const std::string& path) {
        protectedPaths_.push_back(path);
    }
    
    // 添加排除路径
    void addExcludedPath(const std::string& path) {
        excludedPaths_.push_back(path);
    }
    
    MiddlewareResult execute(
        const HttpRequest& request,
        HttpResponse& response,
        MiddlewareContext& context
    ) override;
    
private:
    bool isPathProtected(const std::string& path) const;
    bool isPathExcluded(const std::string& path) const;
    bool matchesPattern(const std::string& path, const std::string& pattern) const;
};

// 速率限制中间件
class RateLimitMiddleware : public BaseMiddleware {
private:
    struct ClientInfo {
        int requestCount;
        std::chrono::steady_clock::time_point windowStart;
    };
    
    std::unordered_map<std::string, ClientInfo> clients_;
    int maxRequests_;
    std::chrono::seconds windowSize_;
    
public:
    RateLimitMiddleware(
        int maxRequests = 100,
        std::chrono::seconds windowSize = std::chrono::seconds(60)
    );
    
    MiddlewareResult execute(
        const HttpRequest& request,
        HttpResponse& response,
        MiddlewareContext& context
    ) override;
    
private:
    std::string getClientIdentifier(const HttpRequest& request) const;
    void cleanupExpiredEntries();
};

// 压缩中间件
class CompressionMiddleware : public BaseMiddleware {
private:
    std::vector<std::string> supportedEncodings_;
    size_t minCompressionSize_;
    std::vector<std::string> compressibleTypes_;
    
public:
    CompressionMiddleware(
        const std::vector<std::string>& supportedEncodings = {"gzip", "deflate"},
        size_t minCompressionSize = 1024,
        const std::vector<std::string>& compressibleTypes = {
            "text/html", "text/css", "text/javascript", "application/json", "application/xml"
        }
    );
    
    MiddlewareResult execute(
        const HttpRequest& request,
        HttpResponse& response,
        MiddlewareContext& context
    ) override;
    
private:
    std::string selectBestEncoding(const std::string& acceptEncoding) const;
    bool isContentTypeCompressible(const std::string& contentType) const;
    std::string compressContent(const std::string& content, const std::string& encoding) const;
};

// 中间件管理器
class MiddlewareManager {
private:
    std::vector<std::unique_ptr<IMiddleware>> middlewares_;
    bool sorted_;
    
public:
    MiddlewareManager();
    ~MiddlewareManager() = default;
    
    // 添加中间件
    void addMiddleware(std::unique_ptr<IMiddleware> middleware);
    
    // 便捷方法添加预定义中间件
    void addCorsMiddleware(
        const std::vector<std::string>& allowedOrigins = {"*"},
        const std::vector<std::string>& allowedMethods = {"GET", "POST", "PUT", "DELETE", "OPTIONS"}
    );
    
    void addLoggingMiddleware(bool logRequestBody = false, bool logResponseBody = false);
    void addAuthMiddleware(const std::vector<std::string>& protectedPaths = {});
    void addRateLimitMiddleware(int maxRequests = 100, std::chrono::seconds windowSize = std::chrono::seconds(60));
    void addCompressionMiddleware();
    
    // 执行所有中间件
    MiddlewareResult executeAll(
        const HttpRequest& request,
        HttpResponse& response,
        MiddlewareContext& context
    );
    
    // 获取中间件数量
    size_t getMiddlewareCount() const { return middlewares_.size(); }
    
    // 获取中间件列表
    std::vector<std::string> getMiddlewareNames() const;
    
    // 清空所有中间件
    void clear();
    
private:
    void sortMiddlewares();
};

// 中间件工厂
class MiddlewareFactory {
public:
    // 创建CORS中间件
    static std::unique_ptr<IMiddleware> createCorsMiddleware(
        const std::vector<std::string>& allowedOrigins = {"*"}
    );
    
    // 创建日志中间件
    static std::unique_ptr<IMiddleware> createLoggingMiddleware(
        bool logRequestBody = false
    );
    
    // 创建认证中间件
    static std::unique_ptr<IMiddleware> createAuthMiddleware(
        const std::vector<std::string>& protectedPaths = {}
    );
    
    // 创建速率限制中间件
    static std::unique_ptr<IMiddleware> createRateLimitMiddleware(
        int maxRequests = 100
    );
    
    // 创建压缩中间件
    static std::unique_ptr<IMiddleware> createCompressionMiddleware();
};

} // namespace middleware
