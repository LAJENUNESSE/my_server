#pragma once

#include <functional>
#include <string>
#include <memory>
#include "SecurityService.h"
#include "net/HttpRequest.h"
#include "net/HttpResponse.h"

namespace base {

/**
 * @brief 安全中间件类
 * 
 * 提供HTTP请求的安全验证功能，包括JWT认证、API密钥验证等
 */
class SecurityMiddleware {
public:
    /**
     * @brief HTTP处理函数类型
     */
    using HttpHandler = std::function<void(const HttpRequest&, HttpResponse&)>;

    /**
     * @brief 构造函数
     * @param securityService 安全服务实例
     */
    explicit SecurityMiddleware(std::shared_ptr<SecurityService> securityService);

    /**
     * @brief 包装HTTP处理函数，添加安全验证
     * @param handler 原始处理函数
     * @return 包装后的处理函数
     */
    HttpHandler wrapHandler(HttpHandler handler);

    /**
     * @brief 包装需要特定角色权限的处理函数
     * @param handler 原始处理函数
     * @param requiredRole 所需的最小角色
     * @return 包装后的处理函数
     */
    HttpHandler wrapHandlerWithRole(HttpHandler handler, UserRole requiredRole);

    /**
     * @brief 创建认证相关的API端点处理函数
     */
    HttpHandler createLoginHandler();
    HttpHandler createLogoutHandler();
    HttpHandler createRefreshHandler();
    HttpHandler createProfileHandler();

    /**
     * @brief 创建API密钥管理端点处理函数
     */
    HttpHandler createApiKeyGenerateHandler();
    HttpHandler createApiKeyListHandler();
    HttpHandler createApiKeyRevokeHandler();

private:
    std::shared_ptr<SecurityService> securityService_;

    /**
     * @brief 从请求中提取JWT令牌
     * @param request HTTP请求
     * @return JWT令牌字符串，如果不存在则返回空字符串
     */
    std::string extractJwtToken(const HttpRequest& request);

    /**
     * @brief 从请求中提取API密钥
     * @param request HTTP请求  
     * @return API密钥字符串，如果不存在则返回空字符串
     */
    std::string extractApiKey(const HttpRequest& request);

    /**
     * @brief 获取客户端IP地址
     * @param request HTTP请求
     * @return 客户端IP地址
     */
    std::string getClientIp(const HttpRequest& request);

    /**
     * @brief 获取用户代理
     * @param request HTTP请求
     * @return 用户代理字符串
     */
    std::string getUserAgent(const HttpRequest& request);

    /**
     * @brief 发送认证失败响应
     * @param response HTTP响应
     * @param message 错误消息
     */
    void sendAuthenticationError(HttpResponse& response, const std::string& message);

    /**
     * @brief 发送权限不足响应
     * @param response HTTP响应
     * @param message 错误消息
     */
    void sendAuthorizationError(HttpResponse& response, const std::string& message);

    /**
     * @brief 发送成功响应
     * @param response HTTP响应
     * @param data 响应数据
     */
    void sendSuccessResponse(HttpResponse& response, const nlohmann::json& data);

    /**
     * @brief 发送错误响应
     * @param response HTTP响应
     * @param statusCode HTTP状态码
     * @param message 错误消息
     */
    void sendErrorResponse(HttpResponse& response, int statusCode, const std::string& message);

    /**
     * @brief 验证请求内容类型
     * @param request HTTP请求
     * @return 是否为有效的JSON请求
     */
    bool isValidJsonRequest(const HttpRequest& request);

    /**
     * @brief 解析请求体为JSON
     * @param request HTTP请求
     * @return 解析后的JSON对象，失败时返回空的optional
     */
    std::optional<nlohmann::json> parseRequestBody(const HttpRequest& request);
};

} // namespace base
