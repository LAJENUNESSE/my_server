#include "gtest/gtest.h"
#include "http/HttpRouter.h"
#include "http/HttpRequest.h"
#include "http/HttpResponse.h"
#include <fstream>
#include <filesystem>

class StaticFileServiceTest : public ::testing::Test {
protected:
    void SetUp() override {
        router = std::make_unique<HttpRouter>();
        
        // 设置测试用的www根目录
        wwwRoot = "/home/lajenunesse/projects/cpp/my_server/www";
        
        // 为路由器添加静态文件服务
        router->serveStatic("/", wwwRoot);
    }

    std::unique_ptr<HttpRouter> router;
    std::string wwwRoot;
    
    HttpRequest createGetRequest(const std::string& path) {
        HttpRequest req;
        std::string method = "GET";
        req.setMethod(method.c_str(), method.c_str() + method.size());
        req.setPath(path.c_str(), path.c_str() + path.size());
        req.setVersion(HttpRequest::kHttp11);
        return req;
    }
};

// 测试访问根路径时返回 index.html
TEST_F(StaticFileServiceTest, ServeIndexHtml) {
    HttpRequest req = createGetRequest("/");
    HttpResponse resp(false);
    
    router->route(req, &resp);
    
    EXPECT_EQ(resp.statusCode(), HttpResponse::k200Ok);
    
    // 检查Content-Type是否正确设置为HTML
    EXPECT_EQ(resp.getHeader("Content-Type"), "text/html");
    
    // 检查响应体是否包含HTML内容
    const std::string& body = resp.body();
    EXPECT_TRUE(body.find("<!DOCTYPE html>") != std::string::npos);
    EXPECT_TRUE(body.find("Welcome to Your C++ HTTP Server!") != std::string::npos);
}

// 测试访问 /index.html 路径
TEST_F(StaticFileServiceTest, ServeIndexHtmlExplicit) {
    HttpRequest req = createGetRequest("/index.html");
    HttpResponse resp(false);
    
    router->route(req, &resp);
    
    EXPECT_EQ(resp.statusCode(), HttpResponse::k200Ok);
    EXPECT_EQ(resp.getHeader("Content-Type"), "text/html");
}

// 测试访问CSS文件
TEST_F(StaticFileServiceTest, ServeCssFile) {
    HttpRequest req = createGetRequest("/css/style.css");
    HttpResponse resp(false);
    
    router->route(req, &resp);
    
    EXPECT_EQ(resp.statusCode(), HttpResponse::k200Ok);
    EXPECT_EQ(resp.getHeader("Content-Type"), "text/css");
}

// 测试访问不存在的文件返回404
TEST_F(StaticFileServiceTest, FileNotFound) {
    HttpRequest req = createGetRequest("/nonexistent.html");
    HttpResponse resp(false);
    
    router->route(req, &resp);
    
    EXPECT_EQ(resp.statusCode(), HttpResponse::k404NotFound);
}

// 测试不同文件类型的Content-Type设置
TEST_F(StaticFileServiceTest, ContentTypeMapping) {
    // 创建临时测试文件
    std::string testDir = wwwRoot + "/test";
    std::filesystem::create_directory(testDir);
    
    // 创建不同类型的测试文件
    std::ofstream jsFile(testDir + "/test.js");
    jsFile << "console.log('test');";
    jsFile.close();
    
    std::ofstream jsonFile(testDir + "/test.json");
    jsonFile << "{\"test\": true}";
    jsonFile.close();
    
    // 测试JavaScript文件
    HttpRequest jsReq = createGetRequest("/test/test.js");
    HttpResponse jsResp(false);
    router->route(jsReq, &jsResp);
    EXPECT_EQ(jsResp.statusCode(), HttpResponse::k200Ok);
    EXPECT_EQ(jsResp.getHeader("Content-Type"), "application/javascript");
    
    // 测试JSON文件
    HttpRequest jsonReq = createGetRequest("/test/test.json");
    HttpResponse jsonResp(false);
    router->route(jsonReq, &jsonResp);
    EXPECT_EQ(jsonResp.statusCode(), HttpResponse::k200Ok);
    EXPECT_EQ(jsonResp.getHeader("Content-Type"), "application/json");
    
    // 清理测试文件
    std::filesystem::remove_all(testDir);
}

// 测试路径安全性 - 防止目录遍历攻击
TEST_F(StaticFileServiceTest, PreventDirectoryTraversal) {
    HttpRequest req = createGetRequest("/../../../etc/passwd");
    HttpResponse resp(false);
    
    router->route(req, &resp);
    
    // 应该返回404而不是实际访问系统文件
    EXPECT_EQ(resp.statusCode(), HttpResponse::k404NotFound);
}

// 测试POST方法不应该访问静态文件
TEST_F(StaticFileServiceTest, OnlyGetMethodAllowed) {
    HttpRequest req;
    std::string method = "POST";
    req.setMethod(method.c_str(), method.c_str() + method.size());
    req.setPath("/index.html", "/index.html" + 11);
    req.setVersion(HttpRequest::kHttp11);
    
    HttpResponse resp(false);
    router->route(req, &resp);
    
    // POST请求应该返回404（或者由其他路由处理）
    EXPECT_EQ(resp.statusCode(), HttpResponse::k404NotFound);
}
