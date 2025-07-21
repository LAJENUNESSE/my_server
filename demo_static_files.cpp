#include "http/HttpRouter.h"
#include "http/HttpRequest.h"
#include "http/HttpResponse.h"
#include <iostream>

int main() {
    // 创建路由器
    HttpRouter router;
    
    // 配置静态文件服务
    std::string wwwRoot = "/home/lajenunesse/projects/cpp/my_server/www";
    router.serveStatic("/", wwwRoot);
    
    // 添加一个API路由作为对比
    router.addRoute(HttpRequest::kGet, "/api/hello", 
        [](const HttpRequest& req, HttpResponse* resp) {
            resp->setStatusCode(HttpResponse::k200Ok);
            resp->setStatusMessage("OK");
            resp->setContentType("application/json");
            resp->setBody("{\"message\":\"Hello from API!\"}");
        });
    
    // 模拟几个请求
    std::vector<std::string> testPaths = {
        "/",
        "/index.html", 
        "/css/style.css",
        "/api/hello",
        "/nonexistent.html"
    };
    
    for (const auto& path : testPaths) {
        std::cout << "\n=== Testing: " << path << " ===\n";
        
        HttpRequest req;
        std::string method = "GET";
        req.setMethod(method.c_str(), method.c_str() + method.size());
        req.setPath(path.c_str(), path.c_str() + path.size());
        req.setVersion(HttpRequest::kHttp11);
        
        HttpResponse resp(false);
        router.route(req, &resp);
        
        std::cout << "Status: " << resp.statusCode() << "\n";
        std::cout << "Content-Type: " << resp.getHeader("Content-Type") << "\n";
        std::cout << "Body size: " << resp.body().size() << " bytes\n";
        
        if (resp.body().size() < 200) {
            std::cout << "Body preview: " << resp.body().substr(0, 100) << "\n";
        } else {
            std::cout << "Body preview: " << resp.body().substr(0, 100) << "...\n";
        }
    }
    
    return 0;
}
