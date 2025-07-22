#pragma once

#include "net/TcpConnection.h"
#include "http/HttpRequest.h"
#include "http/HttpResponse.h"
#include "net/EventLoop.h"
#include <memory>
#include <functional>

/**
 * @brief 异步HTTP请求处理器
 * 
 * 这个类用于处理需要在业务线程中完成的HTTP请求。
 * 它保存连接信息，在业务逻辑完成后能够将响应发送回客户端。
 */
class AsyncHttpRequest {
public:
    using BusinessHandler = std::function<void(const HttpRequest&, HttpResponse&)>;
    
    AsyncHttpRequest(std::shared_ptr<TcpConnection> conn, 
                    const HttpRequest& request,
                    EventLoop* loop)
        : connection_(conn), request_(request), loop_(loop) {}
    
    // 在业务线程中处理请求
    void processInBusinessThread(BusinessHandler handler) {
        // 创建响应对象
        HttpResponse response(true); // 短连接
        
        // 在业务线程中执行业务逻辑
        handler(request_, response);
        
        // 将响应发送任务调度回IO线程
        loop_->runInLoop([conn = connection_, response]() {
            if (conn && conn->connected()) {
                // 在IO线程中发送响应
                Buffer buf;
                response.appendToBuffer(&buf);
                conn->send(buf.retrieveAllAsString());
                
                if (response.closeConnection()) {
                    conn->shutdown();
                }
            }
        });
    }
    
private:
    std::shared_ptr<TcpConnection> connection_;
    HttpRequest request_;
    EventLoop* loop_;
};
