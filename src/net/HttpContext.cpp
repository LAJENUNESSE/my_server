#include "HttpContext.h"
#include "Buffer.h"
#include <charconv>

// 解析请求行
bool HttpContext::processRequestLine(const char *begin, const char *end)
{
    bool succeed = false;
    const char *start = begin;
    const char *space = std::find(start, end, ' ');
    if (space != end && request_.setMethod(start, space))
    {
        start = space + 1;
        space = std::find(start, end, ' ');
        if (space != end)
        {
            const char *question = std::find(start, space, '?');
            if (question != space)
            {
                request_.setPath(start, question);
                request_.setQuery(question, space);
            }
            else
            {
                request_.setPath(start, space);
            }
            start = space + 1;
            succeed = end - start == 8 && std::equal(start, end - 1, "HTTP/1.");
            if (succeed)
            {
                if (*(end - 1) == '1')
                {
                    request_.setVersion(HttpRequest::kHttp11);
                }
                else if (*(end - 1) == '0')
                {
                    request_.setVersion(HttpRequest::kHttp10);
                }
                else
                {
                    succeed = false;
                }
            }
        }
    }
    return succeed;
}

// 解析请求的函数
bool HttpContext::parseRequest(Buffer *buf)
{
    bool ok = true;
    bool hasMore = true;
    while (hasMore)
    {
        if (state_ == kExpectRequestLine)
        {
            const char *crlf = buf->findCRLF();
            if (crlf)
            {
                ok = processRequestLine(buf->peek(), crlf);
                if (ok)
                {
                    buf->retrieveUntil(crlf + 2);
                    state_ = kExpectHeaders;
                }
                else
                {
                    hasMore = false;
                }
            }
            else
            {
                hasMore = false;
            }
        }
        else if (state_ == kExpectHeaders)
        {
            const char *crlf = buf->findCRLF();
            if (crlf)
            {
                const char *colon = std::find(buf->peek(), crlf, ':');
                if (colon != crlf)
                {
                    request_.addHeader(buf->peek(), colon, crlf);
                }
                else
                {
                    // 遇到空行，代表请求头结束
                    // 检查是否有 Content-Length 来决定是否需要继续读取 Body
                    // 注意：头部值可能是非法输入（恶意请求），解析失败直接按 400 处理
                    bool hasBody = false;
                    const std::string &contentLengthStr = request_.getHeader("Content-Length");
                    if (!contentLengthStr.empty())
                    {
                        unsigned long long parsedLength = 0;
                        const char *begin = contentLengthStr.c_str();
                        const char *end = begin + contentLengthStr.size();
                        // 首尾空白跳过（与 std::stoi 行为一致，但不会抛异常）
                        while (begin < end && (*begin == ' ' || *begin == '\t')) ++begin;
                        while (end > begin && (end[-1] == ' ' || end[-1] == '\t')) --end;
                        auto [ptr, ec] = std::from_chars(begin, end, parsedLength);
                        // 请求体上限 100MB，超限按解析失败处理，防止内存耗尽
                        constexpr unsigned long long kMaxBodyLength = 100ULL * 1024 * 1024;
                        if (ec == std::errc() && ptr == end && parsedLength > 0 && parsedLength <= kMaxBodyLength)
                        {
                            hasBody = true;
                        }
                        else if (ec == std::errc() && ptr == end && parsedLength > kMaxBodyLength)
                        {
                            ok = false; // Content-Length 超限，视为坏请求
                            hasMore = false;
                            break;
                        }
                    }

                    if (hasBody)
                    {
                        state_ = kExpectBody;
                    }
                    else
                    {
                        state_ = kGotAll;
                        hasMore = false;
                    }
                }
                buf->retrieveUntil(crlf + 2);
            }
            else
            {
                hasMore = false;
            }
        }
        else if (state_ == kExpectBody)
        {
            const std::string &contentLengthStr = request_.getHeader("Content-Length");
            // 头部已在上方用 from_chars 校验过，这里重新解析同样不可抛异常
            unsigned long long contentLength = 0;
            auto [ptr, ec] = std::from_chars(contentLengthStr.c_str(),
                                             contentLengthStr.c_str() + contentLengthStr.size(),
                                             contentLength);
            if (ec != std::errc() || ptr != contentLengthStr.c_str() + contentLengthStr.size())
            {
                ok = false;
                hasMore = false;
                break;
            }
            if (buf->readableBytes() >= contentLength)
            {
                const char *bodyStart = buf->peek();
                request_.setBody(std::string(bodyStart, bodyStart + contentLength));
                buf->retrieve(contentLength);
                state_ = kGotAll;
                hasMore = false;
            }
            else
            {
                hasMore = false;
            }
        }
    }
    return ok;
}