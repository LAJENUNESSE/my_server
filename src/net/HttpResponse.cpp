#include "HttpResponse.h"
#include "HttpPerformanceOptimizer.h"
#include "Buffer.h"
#include <cstdio>  // for snprintf
#include <cstring> // for strlen

void HttpResponse::appendToBuffer(Buffer *output) const
{
    char buf[32];

    // 添加状态行: "HTTP/1.1 200 OK\r\n"
    snprintf(buf, sizeof(buf), "HTTP/1.1 %d ", statusCode_);
    output->append(buf, strlen(buf));
    output->append(statusMessage_.c_str(), statusMessage_.length());
    output->append("\r\n", 2);

    // 添加 Content-Length
    snprintf(buf, sizeof(buf), "Content-Length: %zd\r\n", body_.size());
    output->append(buf, strlen(buf));

    // 添加连接状态
    output->append(closeConnection_ ? "Connection: close\r\n" : "Connection: Keep-Alive\r\n",
                   closeConnection_ ? 19 : 24);

    // 添加其他 header
    for (const auto &header : headers_)
    {
        output->append(header.first.c_str(), header.first.length());
        output->append(": ", 2);
        output->append(header.second.c_str(), header.second.length());
        output->append("\r\n", 2);
    }

    // 添加 header 和 body 之间的空行
    output->append("\r\n", 2);

    // 添加响应体
    output->append(body_.c_str(), body_.length());
}

void HttpResponse::appendToBufferOptimized(Buffer *output, HttpPerformanceOptimizer* optimizer) const
{
    // Null Object Pattern: use a default optimizer if nullptr is passed
    static NullHttpPerformanceOptimizer nullOptimizer;
    if (!optimizer) {
        optimizer = &nullOptimizer;
    }

    // 使用优化器快速构建响应
    std::string contentType = "text/html";
    auto it = headers_.find("Content-Type");
    if (it != headers_.end()) {
        contentType = it->second;
    }

    // 构建优化的响应头
    std::string optimizedHeader = optimizer->getOptimizedResponseHeader(
        statusCode_, contentType, body_.size());

    // 添加自定义头部（如果有）
    for (const auto &header : headers_) {
        if (header.first != "Content-Type" && 
            header.first != "Content-Length" && 
            header.first != "Connection" &&
            header.first != "Date") {
            optimizedHeader += header.first + ": " + header.second + "\r\n";
        }
    }

    // 添加空行分隔头部和正文
    optimizedHeader += "\r\n";

    // 一次性写入头部
    output->append(optimizedHeader.c_str(), optimizedHeader.length());

    // 添加响应体
    output->append(body_.c_str(), body_.length());
}