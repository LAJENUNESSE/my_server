#include <curl/curl.h>
#include <iostream>
#include <string>
#include <vector>
#include <thread>
#include <chrono>
#include <spdlog/spdlog.h>

// 回调函数来接收响应数据
size_t WriteCallback(void* contents, size_t size, size_t nmemb, std::string* userp) {
    userp->append((char*)contents, size * nmemb);
    return size * nmemb;
}

// 简单的HTTP GET测试
bool testHttpGet(const std::string& url) {
    CURL* curl;
    CURLcode res;
    std::string response;
    
    curl = curl_easy_init();
    if (curl) {
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
        
        res = curl_easy_perform(curl);
        
        long response_code;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response_code);
        
        curl_easy_cleanup(curl);
        
        if (res == CURLE_OK) {
            spdlog::info("HTTP GET 成功: {} (状态码: {})", url, response_code);
            spdlog::info("响应内容 (前100字符): {}", 
                         response.length() > 100 ? response.substr(0, 100) + "..." : response);
            return response_code == 200;
        } else {
            spdlog::error("HTTP GET 失败: {} (错误: {})", url, curl_easy_strerror(res));
            return false;
        }
    }
    return false;
}

int main(int argc, char* argv[]) {
    spdlog::set_level(spdlog::level::info);
    
    // 初始化libcurl
    curl_global_init(CURL_GLOBAL_DEFAULT);
    
    std::string baseUrl = "http://localhost:9999";
    if (argc > 1) {
        baseUrl = argv[1];
    }
    
    spdlog::info("=== 简单HTTP客户端测试 ===");
    spdlog::info("目标服务器: {}", baseUrl);
    
    // 测试不同的端点
    std::vector<std::string> endpoints = {
        "/",
        "/index.html",
        "/api/health",
        "/api/test"
    };
    
    int successCount = 0;
    for (const auto& endpoint : endpoints) {
        std::string fullUrl = baseUrl + endpoint;
        spdlog::info("\n--- 测试端点: {} ---", endpoint);
        
        if (testHttpGet(fullUrl)) {
            successCount++;
        }
        
        // 短暂延迟
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    
    spdlog::info("\n=== 测试结果 ===");
    spdlog::info("成功: {}/{}", successCount, endpoints.size());
    spdlog::info("成功率: {:.1f}%", (double)successCount / endpoints.size() * 100);
    
    // 清理libcurl
    curl_global_cleanup();
    
    return successCount == endpoints.size() ? 0 : 1;
}
