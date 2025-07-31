#pragma once

#include <string>
#include <map>

class Buffer; // 前向声明
class HttpPerformanceOptimizer; // 前向声明

class HttpResponse
{
public:
    // HTTP 状态码
    enum HttpStatusCode
    {
        kUnknown, // 0: 未知状态码（用于未识别或未定义的HTTP状态）

        k101SwitchingProtocols = 101, // 协议切换：服务器同意客户端请求切换协议（如WebSocket）
        k200Ok = 200,               // 请求成功：服务器已正确处理请求并返回所需内容
        k301MovedPermanently = 301, // 永久重定向：请求的资源已永久移动到新URL
        k400BadRequest = 400,       // 错误请求：客户端请求语法错误，服务器无法解析
        k401Unauthorized = 401,     // 未经授权：请求需要用户验证或授权
        k403Forbidden = 403,        // 禁止访问：服务器理解请求但拒绝执行（通常因权限不足）
        k404NotFound = 404,         // 资源不存在：服务器找不到请求的资源
        k500InternalError = 500,    // 服务器内部错误：服务器处理请求时发生意外错误
        k503ServiceUnavailable = 503 // 服务不可用：服务器暂时过载或维护中
    };

    explicit HttpResponse(bool close)
        : statusCode_(kUnknown),
          closeConnection_(close) {}

    void setStatusCode(HttpStatusCode code) { statusCode_ = code; }
    void setStatusMessage(const std::string &message) { statusMessage_ = message; }
    void setCloseConnection(bool on) { closeConnection_ = on; }
    bool closeConnection() const { return closeConnection_; }
    void setContentType(const std::string &contentType) { addHeader("Content-Type", contentType); }
    void addHeader(const std::string &key, const std::string &value) { headers_[key] = value; }
    std::string getHeader(const std::string &key) const {
        auto it = headers_.find(key);
        return it != headers_.end() ? it->second : "";
    }
    void setBody(const std::string &body) { body_ = body; }

    // 将 HttpResponse 对象的内容序列化到缓冲区
    void appendToBuffer(Buffer *output) const;
    
    // 性能优化版本：使用优化器快速构建响应
    void appendToBufferOptimized(Buffer *output, HttpPerformanceOptimizer* optimizer) const;
    
    HttpStatusCode statusCode() const { return statusCode_; }
    const std::string &body() const { return body_; }

private:
    std::map<std::string, std::string> headers_;
    HttpStatusCode statusCode_;
    std::string statusMessage_;
    bool closeConnection_; // 是否保持长连接
    std::string body_;
};
