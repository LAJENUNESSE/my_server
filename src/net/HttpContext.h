#pragma once

#include "HttpRequest.h"

class Buffer; // 前向声明

// HTTP 上下文类，用于解析 HTTP 请求
class HttpContext
{
public:
    // 解析状态
    enum HttpRequestParseState
    {
        kExpectRequestLine,
        kExpectHeaders,
        kExpectBody,
        kGotAll,
    };

    HttpContext() : state_(kExpectRequestLine) {}

    // 解析请求
    bool parseRequest(Buffer *buf);

    bool gotAll() const { return state_ == kGotAll; }

    void reset()
    {
        state_ = kExpectRequestLine;
        HttpRequest dummy;
        request_.swap(dummy);
    }

    const HttpRequest &request() const { return request_; }
    HttpRequest &request() { return request_; }

private:
    // 解析请求行
    bool processRequestLine(const char *begin, const char *end);

    HttpRequestParseState state_;
    HttpRequest request_;
};
