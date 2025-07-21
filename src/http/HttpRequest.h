#pragma once

#include <string>
#include <map>

// HTTP 请求类
class HttpRequest
{
public:
    // HTTP 请求方法
    enum Method
    {
        kInvalid,
        kGet,
        kPost,
        kHead,
        kPut,
        kDelete
    };
    // HTTP 版本
    enum Version
    {
        kUnknown,
        kHttp10,
        kHttp11
    };

    HttpRequest() : method_(kInvalid), version_(kUnknown) {}

    void setVersion(Version v) { version_ = v; }
    Version getVersion() const { return version_; }
    
    void setBody(const std::string &body) { body_ = body; }
    const std::string &body() const { return body_; }

    bool setMethod(const char *start, const char *end)
    {
        std::string m(start, end);
        if (m == "GET")
        {
            method_ = kGet;
        }
        else if (m == "POST")
        {
            method_ = kPost;
        }
        else
        {
            method_ = kInvalid;
        }
        return method_ != kInvalid;
    }
    Method method() const { return method_; }

    void setPath(const char *start, const char *end)
    {
        path_.assign(start, end);
    }
    const std::string &path() const { return path_; }

    void setQuery(const char *start, const char *end)
    {
        query_.assign(start, end);
    }
    const std::string &query() const { return query_; }

    // 添加请求头
    void addHeader(const char *start, const char *colon, const char *end)
    {
        std::string field(start, colon);
        ++colon;
        while (colon < end && isspace(*colon))
        {
            ++colon;
        }
        std::string value(colon, end);
        while (!value.empty() && isspace(value[value.size() - 1]))
        {
            value.resize(value.size() - 1);
        }
        headers_[field] = value;
    }

    // 根据 "key" 获取 "value"
    std::string getHeader(const std::string &field) const
    {
        std::string result;
        auto it = headers_.find(field);
        if (it != headers_.end())
        {
            result = it->second;
        }
        return result;
    }

    const std::map<std::string, std::string> &headers() const { return headers_; }

    void swap(HttpRequest &that)
    {
        std::swap(method_, that.method_);
        std::swap(version_, that.version_);
        path_.swap(that.path_);
        query_.swap(that.query_);
        headers_.swap(that.headers_);
    }

    // 将请求方法和版本转换为字符串
    std::string methodToString() const
    {
        switch (method_)
        {
        case kGet:
            return "GET";
        case kPost:
            return "POST";
        case kHead:
            return "HEAD";
        case kPut:
            return "PUT";
        case kDelete:
            return "DELETE";
        default:
            return "UNKNOWN";
        }
    }

    // 将 HTTP 版本转换为字符串
    std::string versionToString() const
    {
        switch (version_)
        {
        case kHttp11:
            return "HTTP/1.1";
        case kHttp10:
            return "HTTP/1.0";
        default:
            return "UNKNOWN";
        }
    }

private:
    Method method_;
    Version version_;
    std::string path_;
    std::string query_;
    std::string body_;
    std::map<std::string, std::string> headers_;
};
