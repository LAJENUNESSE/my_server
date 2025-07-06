#pragma once

#include <string>
#include <map>

class Buffer; // 前向声明

class HttpResponse
{
public:
    // HTTP 状态码
    enum HttpStatusCode
    {
        kUnknown,
        k200Ok = 200,
        k301MovedPermanently = 301,
        k400BadRequest = 400,
        k404NotFound = 404,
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
    void setBody(const std::string &body) { body_ = body; }

    // 将 HttpResponse 对象的内容序列化到缓冲区
    void appendToBuffer(Buffer *output) const;

private:
    std::map<std::string, std::string> headers_;
    HttpStatusCode statusCode_;
    std::string statusMessage_;
    bool closeConnection_; // 是否保持长连接
    std::string body_;
};
