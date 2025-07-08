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

    // 处理路由
    void route(const HttpRequest& req, HttpResponse* resp) {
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
    // 默认的 404 处理
    static void notFoundHandler(const HttpRequest&, HttpResponse* resp) {
        resp->setStatusCode(HttpResponse::k404NotFound);
        resp->setStatusMessage("Not Found");
        resp->setCloseConnection(true);
    }

    // 存储路由规则的嵌套 map: [Method -> [Path -> Callback]]
    std::map<HttpRequest::Method, std::map<std::string, HttpCallback>> routes_;
};
