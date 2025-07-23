#include "UserAuthService.h"
#include "spdlog/spdlog.h"
#include "nlohmann/json.hpp"

namespace base {

bool SimpleUserAuthService::authenticate(const std::string& username, const std::string& password) {
    spdlog::info("Authentication attempt for user: {}", username);
    
    // 【演示逻辑】实际项目中这里应该查询数据库或调用外部认证服务
    // 目前保持与原来main.cpp中相同的简单验证逻辑
    bool isValid = (username == "admin" && password == "123456");
    
    if (isValid) {
        spdlog::info("Authentication successful for user: {}", username);
    } else {
        spdlog::warn("Authentication failed for user: {}", username);
    }
    
    return isValid;
}

std::string SimpleUserAuthService::getUserInfo(const std::string& username) {
    spdlog::debug("Retrieving user info for: {}", username);
    
    // 【演示逻辑】返回简单的用户信息
    if (username == "admin") {
        nlohmann::json userInfo;
        userInfo["username"] = username;
        userInfo["role"] = "administrator";
        userInfo["email"] = "admin@example.com";
        userInfo["lastLogin"] = "2025-07-23T10:30:00Z";
        
        return userInfo.dump();
    }
    
    // 用户不存在
    return "";
}

} // namespace base
