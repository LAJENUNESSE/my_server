#include "HttpResponse.h"
#include "../net/Buffer.h"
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