#pragma once

#include "HttpRequest.h"
#include "HttpResponse.h"
#include <functional>
#include <memory>

class TcpConnection;

/**
 * @brief 异步HTTP响应处理器
 * 
 * 这个类用于处理异步HTTP请求，允许业务逻辑在后台线程中处理，
 * 完成后自动将响应发送回客户端。
 */
class AsyncHttpResponse {
public:
    using ResponseSender = std::function<void(const HttpResponse& response)>;
    
    AsyncHttpResponse(const HttpRequest& request, ResponseSender sender)
        : request_(request), sender_(sender), completed_(false) {}
    
    // 获取请求对象
    const HttpRequest& getRequest() const { return request_; }
    
    // 完成响应并发送
    void complete(const HttpResponse& response) {
        if (!completed_) {
            completed_ = true;
            sender_(response);
        }
    }
    
    // 检查是否已完成
    bool isCompleted() const { return completed_; }
    
private:
    HttpRequest request_;
    ResponseSender sender_;
    bool completed_;
};

using AsyncHttpResponsePtr = std::shared_ptr<AsyncHttpResponse>;
