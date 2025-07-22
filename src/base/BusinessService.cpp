#include "BusinessService.h"
#include "spdlog/spdlog.h"
#include "nlohmann/json.hpp"
#include <sstream>
#include <iomanip>
#include <random>

bool UserAuthService::handleRequest(const HttpRequest& request, HttpResponse& response) {
    try {
        spdlog::info("[{}] Processing authentication request", getServiceName());
        
        // 验证请求方法
        if (request.method() != HttpRequest::kPost) {
            response.setStatusCode(HttpResponse::k400BadRequest);
            response.setContentType("application/json");
            response.setBody(R"({"status":"error", "message":"Method not allowed"})");
            return false;
        }
        
        // 验证Content-Type
        if (request.getHeader("Content-Type") != "application/json") {
            response.setStatusCode(HttpResponse::k400BadRequest);
            response.setContentType("application/json");
            response.setBody(R"({"status":"error", "message":"Content-Type must be application/json"})");
            return false;
        }
        
        // 解析JSON请求体
        auto jsonData = nlohmann::json::parse(request.body());
        std::string username = jsonData.value("username", "");
        std::string password = jsonData.value("password", "");
        
        if (username.empty() || password.empty()) {
            response.setStatusCode(HttpResponse::k400BadRequest);
            response.setContentType("application/json");
            response.setBody(R"({"status":"error", "message":"Username and password are required"})");
            return false;
        }
        
        spdlog::info("[{}] Authenticating user: {}", getServiceName(), username);
        
        // 执行认证逻辑（包含模拟的数据库查询延迟）
        AuthResult result = authenticateUser(username, password);
        
        // 构建响应
        nlohmann::json responseJson;
        responseJson["status"] = result.success ? "success" : "error";
        responseJson["message"] = result.message;
        
        if (result.success) {
            responseJson["token"] = result.token;
            responseJson["username"] = username;
            response.setStatusCode(HttpResponse::k200Ok);
            spdlog::info("[{}] Authentication successful for user: {}", getServiceName(), username);
        } else {
            response.setStatusCode(HttpResponse::k401Unauthorized);
            spdlog::warn("[{}] Authentication failed for user: {}", getServiceName(), username);
        }
        
        response.setContentType("application/json");
        response.setBody(responseJson.dump());
        
        return true;
        
    } catch (const nlohmann::json::exception& e) {
        spdlog::error("[{}] JSON parsing error: {}", getServiceName(), e.what());
        response.setStatusCode(HttpResponse::k400BadRequest);
        response.setContentType("application/json");
        response.setBody(R"({"status":"error", "message":"Invalid JSON format"})");
        return false;
    } catch (const std::exception& e) {
        spdlog::error("[{}] Unexpected error: {}", getServiceName(), e.what());
        response.setStatusCode(HttpResponse::k500InternalError);
        response.setContentType("application/json");
        response.setBody(R"({"status":"error", "message":"Internal server error"})");
        return false;
    }
}

UserAuthService::AuthResult UserAuthService::authenticateUser(const std::string& username, const std::string& password) {
    // 模拟数据库查询延迟
    simulateDatabaseQuery();
    
    // 简单的认证逻辑（实际应用中应该查询数据库）
    if (username == "admin" && password == "123456") {
        return {
            .success = true,
            .message = "Login successful",
            .token = generateToken(username)
        };
    } else if (username == "user" && password == "password") {
        return {
            .success = true,
            .message = "Login successful",
            .token = generateToken(username)
        };
    } else {
        // 模拟验证失败也需要时间，防止时序攻击
        simulateBusinessDelay(30);
        return {
            .success = false,
            .message = "Invalid username or password",
            .token = ""
        };
    }
}

std::string UserAuthService::generateToken(const std::string& username) {
    // 简单的token生成（实际应用中应该使用JWT或其他安全token）
    static std::random_device rd;
    static std::mt19937 gen(rd());
    static std::uniform_int_distribution<> dis(0, 15);
    
    std::stringstream ss;
    ss << username << "_";
    
    // 生成随机hex字符串
    for (int i = 0; i < 32; ++i) {
        ss << std::hex << dis(gen);
    }
    
    // 添加时间戳
    auto now = std::chrono::system_clock::now();
    auto timestamp = std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
    ss << "_" << timestamp;
    
    return ss.str();
}
