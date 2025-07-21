#pragma once

#include "HttpRequest.h"
#include "HttpResponse.h"
#include <functional>
#include <map>
#include <string>
#include <filesystem>
#include <fstream>

// 定义处理 HTTP 请求的回调函数类型
using HttpCallback = std::function<void(const HttpRequest&, HttpResponse*)>;

class HttpRouter {
public:
    // 添加路由规则
    void addRoute(HttpRequest::Method method, const std::string& path, const HttpCallback& cb) {
        routes_[method][path] = cb;
    }

    // 配置静态文件服务
    void serveStatic(const std::string& urlPrefix, const std::string& rootPath) {
        staticUrlPrefix_ = urlPrefix;
        staticRootPath_ = rootPath;
        staticFileEnabled_ = true;
    }

    // 处理路由
    void route(const HttpRequest& req, HttpResponse* resp) {
        // 首先检查是否是GET请求的静态文件
        if (staticFileEnabled_ && req.method() == HttpRequest::kGet) {
            if (serveStaticFile(req, resp)) {
                return;
            }
        }
        
        // 然后检查动态路由
        auto method_it = routes_.find(req.method());
        if (method_it != routes_.end()) {
            auto& path_map = method_it->second;
            auto path_it = path_map.find(req.path());
            if (path_it != path_map.end()) {
                // 找到了匹配的处理函数，执行它
                path_it->second(req, resp);
                return;
            }
        }
        // 如果没有找到任何匹配的路由，则调用默认的 404 处理函数
        notFoundHandler(req, resp);
    }

private:
    // 静态文件服务
    bool serveStaticFile(const HttpRequest& req, HttpResponse* resp) {
        std::string requestPath = req.path();
        
        // 检查URL前缀
        if (requestPath.find(staticUrlPrefix_) != 0) {
            return false;
        }
        
        // 移除URL前缀
        std::string relativePath = requestPath.substr(staticUrlPrefix_.length());
        
        // 如果是根路径，默认返回index.html
        if (relativePath.empty() || relativePath == "/") {
            relativePath = "/index.html";
        }
        
        // 确保路径以/开头
        if (!relativePath.empty() && relativePath[0] != '/') {
            relativePath = "/" + relativePath;
        }
        
        // 构建实际文件路径
        std::string filePath = staticRootPath_ + relativePath;
        
        // 安全检查：防止目录遍历攻击
        try {
            std::string canonicalPath = std::filesystem::canonical(filePath);
            std::string canonicalRoot = std::filesystem::canonical(staticRootPath_);
            
            // 检查文件路径是否在根目录内
            if (canonicalPath.find(canonicalRoot) != 0) {
                return false; // 目录遍历攻击
            }
        } catch (const std::filesystem::filesystem_error&) {
            return false; // 文件不存在或其他文件系统错误
        }
        
        // 检查文件是否存在且是常规文件
        if (!std::filesystem::exists(filePath) || !std::filesystem::is_regular_file(filePath)) {
            return false;
        }
        
        // 读取文件内容
        std::ifstream file(filePath, std::ios::binary);
        if (!file.is_open()) {
            return false;
        }
        
        std::string content((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());
        file.close();
        
        // 设置响应
        resp->setStatusCode(HttpResponse::k200Ok);
        resp->setStatusMessage("OK");
        resp->setContentType(getContentType(filePath));
        resp->setBody(content);
        
        return true;
    }
    
    // 根据文件扩展名获取Content-Type
    std::string getContentType(const std::string& filePath) {
        std::string extension = std::filesystem::path(filePath).extension();
        
        if (extension == ".html" || extension == ".htm") {
            return "text/html";
        } else if (extension == ".css") {
            return "text/css";
        } else if (extension == ".js") {
            return "application/javascript";
        } else if (extension == ".json") {
            return "application/json";
        } else if (extension == ".png") {
            return "image/png";
        } else if (extension == ".jpg" || extension == ".jpeg") {
            return "image/jpeg";
        } else if (extension == ".gif") {
            return "image/gif";
        } else if (extension == ".svg") {
            return "image/svg+xml";
        } else if (extension == ".ico") {
            return "image/x-icon";
        } else if (extension == ".txt") {
            return "text/plain";
        } else {
            return "application/octet-stream"; // 默认的二进制类型
        }
    }

    // 默认的 404 处理
    static void notFoundHandler(const HttpRequest&, HttpResponse* resp) {
        resp->setStatusCode(HttpResponse::k404NotFound);
        resp->setStatusMessage("Not Found");
        resp->setCloseConnection(true);
    }

    // 存储路由规则的嵌套 map: [Method -> [Path -> Callback]]
    std::map<HttpRequest::Method, std::map<std::string, HttpCallback>> routes_;
    
    // 静态文件服务配置
    bool staticFileEnabled_ = false;
    std::string staticUrlPrefix_;
    std::string staticRootPath_;
};
