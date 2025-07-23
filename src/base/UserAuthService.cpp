#include "UserAuthService.h"
#include "StructuredLogger.h"
#include "nlohmann/json.hpp"

namespace base {

bool SimpleUserAuthService::authenticate(const std::string& username, const std::string& password) {
    LOG_INFO_JSON("Authentication attempt", {
        {"username", username},
        {"operation", "user_authentication"},
        {"component", "UserAuthService"}
    });
    
    // 【演示逻辑】实际项目中这里应该查询数据库或调用外部认证服务
    // 目前保持与原来main.cpp中相同的简单验证逻辑
    bool isValid = (username == "admin" && password == "123456");
    
    if (isValid) {
        LOG_INFO_JSON("Authentication successful", {
            {"username", username},
            {"operation", "user_authentication"},
            {"result", "success"},
            {"component", "UserAuthService"}
        });
    } else {
        LOG_WARN_JSON("Authentication failed", {
            {"username", username},
            {"operation", "user_authentication"},
            {"result", "failed"},
            {"reason", "invalid_credentials"},
            {"component", "UserAuthService"}
        });
    }
    
    return isValid;
}

std::string SimpleUserAuthService::getUserInfo(const std::string& username) {
    LOG_DEBUG_JSON("Retrieving user info", {
        {"username", username},
        {"operation", "get_user_info"},
        {"component", "UserAuthService"}
    });
    
    // 【演示逻辑】返回简单的用户信息
    if (username == "admin") {
        nlohmann::json userInfo;
        userInfo["username"] = username;
        userInfo["role"] = "administrator";
        userInfo["email"] = "admin@example.com";
        userInfo["lastLogin"] = "2025-07-23T10:30:00Z";
        
        LOG_DEBUG_JSON("User info retrieved successfully", {
            {"username", username},
            {"operation", "get_user_info"},
            {"result", "success"},
            {"component", "UserAuthService"}
        });
        
        return userInfo.dump();
    }
    
    LOG_DEBUG_JSON("User not found", {
        {"username", username},
        {"operation", "get_user_info"},
        {"result", "not_found"},
        {"component", "UserAuthService"}
    });
    
    // 用户不存在
    return "";
}

} // namespace base
