#pragma once

#include "HttpRequest.h"
#include "HttpResponse.h"
#include <functional>
#include <map>
#include <string>

// 定义处理 HTTP 请求的回调函数类型
using HttpCallback = std::function<void(const HttpRequest&, HttpResponse*)>;

class HttpRouter {
public:
    // 添加路由规则
    void addRoute(HttpRequest::Method method, const std::string& path, const HttpCallback& cb) {
        routes_[method][path] = cb;
    }

    // 设置通配符处理器
    void setWildcardHandler(const HttpCallback& cb) {
        wildcard_handler_ = cb;
    }

    // 处理路由
    void route(const HttpRequest& req, HttpResponse* resp) {
        auto method_it = routes_.find(req.method());
        if (method_it != routes_.end()) {
            auto& path_map = method_it->second;
            auto path_it = path_map.find(req.path());
            if (path_it != path_map.end()) {
                // 找到了精确匹配
                path_it->second(req, resp);
                return;
            }
        }

        // 如果没有精确匹配，检查通配符处理器
        if (wildcard_handler_) {
            wildcard_handler_(req, resp);
            return;
        }

        // 如果都没有，则调用默认的 404 处理函数
        notFoundHandler(req, resp);
    }

private:
    // 默认的 404 处理
    static void notFoundHandler(const HttpRequest&, HttpResponse* resp) {
        resp->setStatusCode(HttpResponse::k404NotFound);
        resp->setStatusMessage("Not Found");
        resp->setCloseConnection(true);
    }

    // 存储路由规则的嵌套 map: [Method -> [Path -> Callback]]
    std::map<HttpRequest::Method, std::map<std::string, HttpCallback>> routes_;
    
    // 通配符处理器
    HttpCallback wildcard_handler_;
};
