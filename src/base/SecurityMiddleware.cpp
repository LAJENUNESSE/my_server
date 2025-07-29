#include "SecurityMiddleware.h"
#include "StructuredLogger.h"
#include "TraceContext.h"
#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>

namespace base {

SecurityMiddleware::SecurityMiddleware(std::shared_ptr<SecurityService> securityService)
    : securityService_(securityService) {
    if (!securityService_) {
        throw std::invalid_argument("SecurityService cannot be null");
    }
}

SecurityMiddleware::HttpHandler SecurityMiddleware::wrapHandler(HttpHandler handler) {
    return [this, handler](const HttpRequest& request, HttpResponse& response) {
        std::string path = request.path();
        std::string method = request.methodToString();
        
        // 首先尝试JWT认证
        std::string token = extractJwtToken(request);
        UserRole userRole = UserRole::Guest;
        std::optional<UserSession> session;
        
        if (!token.empty()) {
            auto [authResult, userSession] = securityService_->validateToken(token);
            if (authResult == SecurityService::AuthResult::Success && userSession) {
                userRole = userSession->role;
                session = userSession;
                // 更新用户活动时间
                securityService_->updateUserActivity(userSession->userId);
            } else if (authResult == SecurityService::AuthResult::TokenExpired) {
                sendAuthenticationError(response, "Token expired");
                return;
            }
        } else {
            // 尝试API密钥认证
            std::string apiKey = extractApiKey(request);
            if (!apiKey.empty()) {
                auto authResult = securityService_->validateApiKey(apiKey, path);
                if (authResult == SecurityService::AuthResult::Success) {
                    userRole = UserRole::User; // API密钥默认给予用户权限
                } else {
                    sendAuthenticationError(response, "Invalid API key");
                    return;
                }
            }
        }
        
        // 检查端点权限
        if (!securityService_->checkEndpointPermission(path, method, userRole)) {
            if (userRole == UserRole::Guest) {
                sendAuthenticationError(response, "Authentication required");
            } else {
                sendAuthorizationError(response, "Insufficient permissions");
            }
            return;
        }
        
        // 调用原始处理函数
        try {
            handler(request, response);
        } catch (const std::exception& e) {
            nlohmann::json errorFields = {
                {"component", "SecurityMiddleware"},
                {"error_type", "handler_exception"},
                {"exception_message", e.what()},
                {"path", path},
                {"method", method}
            };
            StructuredLogger::logWithFields(spdlog::level::err,
                "Handler execution failed", errorFields);
            
            sendErrorResponse(response, 500, "Internal server error");
        }
    };
}

SecurityMiddleware::HttpHandler SecurityMiddleware::wrapHandlerWithRole(
    HttpHandler handler, 
    UserRole requiredRole
) {
    return [this, handler, requiredRole](const HttpRequest& request, HttpResponse& response) {
        std::string token = extractJwtToken(request);
        
        if (token.empty()) {
            sendAuthenticationError(response, "Authentication required");
            return;
        }
        
        auto [authResult, session] = securityService_->validateToken(token);
        if (authResult != SecurityService::AuthResult::Success || !session) {
            sendAuthenticationError(response, "Invalid or expired token");
            return;
        }
        
        // 检查角色权限
        if (static_cast<int>(session->role) < static_cast<int>(requiredRole)) {
            sendAuthorizationError(response, "Insufficient role permissions");
            return;
        }
        
        // 更新用户活动时间
        securityService_->updateUserActivity(session->userId);
        
        // 调用原始处理函数
        handler(request, response);
    };
}

SecurityMiddleware::HttpHandler SecurityMiddleware::createLoginHandler() {
    return [this](const HttpRequest& request, HttpResponse& response) {
        TraceGuard traceGuard("auth_login");
        
        if (!isValidJsonRequest(request)) {
            sendErrorResponse(response, 400, "Content-Type must be application/json");
            return;
        }
        
        auto requestData = parseRequestBody(request);
        if (!requestData) {
            sendErrorResponse(response, 400, "Invalid JSON in request body");
            return;
        }
        
        if (!requestData->contains("username") || !requestData->contains("password")) {
            sendErrorResponse(response, 400, "Username and password are required");
            return;
        }
        
        std::string username = (*requestData)["username"];
        std::string password = (*requestData)["password"];
        std::string clientIp = getClientIp(request);
        std::string userAgent = getUserAgent(request);
        
        auto [authResult, token] = securityService_->authenticateUser(
            username, password, clientIp, userAgent
        );
        
        nlohmann::json responseData;
        
        switch (authResult) {
            case SecurityService::AuthResult::Success:
                responseData = {
                    {"status", "success"},
                    {"token", token},
                    {"message", "Login successful"}
                };
                sendSuccessResponse(response, responseData);
                break;
                
            case SecurityService::AuthResult::InvalidCredentials:
                sendErrorResponse(response, 401, "Invalid username or password");
                break;
                
            case SecurityService::AuthResult::RateLimited:
                sendErrorResponse(response, 429, "Too many login attempts. Please try again later.");
                break;
                
            case SecurityService::AuthResult::AccountLocked:
                sendErrorResponse(response, 423, "Account is locked");
                break;
                
            default:
                sendErrorResponse(response, 500, "Authentication service error");
                break;
        }
    };
}

SecurityMiddleware::HttpHandler SecurityMiddleware::createLogoutHandler() {
    return [this](const HttpRequest& request, HttpResponse& response) {
        TraceGuard traceGuard("auth_logout");
        
        std::string token = extractJwtToken(request);
        if (token.empty()) {
            sendErrorResponse(response, 400, "No token provided");
            return;
        }
        
        securityService_->logout(token);
        
        nlohmann::json responseData = {
            {"status", "success"},
            {"message", "Logout successful"}
        };
        sendSuccessResponse(response, responseData);
    };
}

SecurityMiddleware::HttpHandler SecurityMiddleware::createRefreshHandler() {
    return [this](const HttpRequest& request, HttpResponse& response) {
        TraceGuard traceGuard("auth_refresh");
        
        std::string token = extractJwtToken(request);
        if (token.empty()) {
            sendErrorResponse(response, 400, "No token provided");
            return;
        }
        
        std::string newToken = securityService_->refreshToken(token);
        if (newToken.empty()) {
            sendErrorResponse(response, 401, "Token refresh failed");
            return;
        }
        
        nlohmann::json responseData = {
            {"status", "success"},
            {"token", newToken},
            {"message", "Token refreshed successfully"}
        };
        sendSuccessResponse(response, responseData);
    };
}

SecurityMiddleware::HttpHandler SecurityMiddleware::createProfileHandler() {
    return [this](const HttpRequest& request, HttpResponse& response) {
        TraceGuard traceGuard("auth_profile");
        
        std::string token = extractJwtToken(request);
        if (token.empty()) {
            sendAuthenticationError(response, "Authentication required");
            return;
        }
        
        auto [authResult, session] = securityService_->validateToken(token);
        if (authResult != SecurityService::AuthResult::Success || !session) {
            sendAuthenticationError(response, "Invalid or expired token");
            return;
        }
        
        auto loginTime = std::chrono::duration_cast<std::chrono::seconds>(
            session->loginTime.time_since_epoch()).count();
        auto lastActivity = std::chrono::duration_cast<std::chrono::seconds>(
            session->lastActivityTime.time_since_epoch()).count();
        
        nlohmann::json responseData = {
            {"status", "success"},
            {"user", {
                {"id", session->userId},
                {"username", session->username},
                {"role", SecurityService::roleToString(session->role)},
                {"login_time", loginTime},
                {"last_activity", lastActivity},
                {"client_ip", session->clientIp}
            }}
        };
        sendSuccessResponse(response, responseData);
    };
}

SecurityMiddleware::HttpHandler SecurityMiddleware::createApiKeyGenerateHandler() {
    return wrapHandlerWithRole([this](const HttpRequest& request, HttpResponse& response) {
        TraceGuard traceGuard("api_key_generate");
        
        if (!isValidJsonRequest(request)) {
            sendErrorResponse(response, 400, "Content-Type must be application/json");
            return;
        }
        
        auto requestData = parseRequestBody(request);
        if (!requestData) {
            sendErrorResponse(response, 400, "Invalid JSON in request body");
            return;
        }
        
        if (!requestData->contains("name")) {
            sendErrorResponse(response, 400, "API key name is required");
            return;
        }
        
        std::string name = (*requestData)["name"];
        std::unordered_set<std::string> allowedEndpoints;
        
        if (requestData->contains("endpoints") && (*requestData)["endpoints"].is_array()) {
            for (const auto& endpoint : (*requestData)["endpoints"]) {
                if (endpoint.is_string()) {
                    allowedEndpoints.insert(endpoint);
                }
            }
        }
        
        int expirationDays = requestData->value("expiration_days", 365);
        
        auto [keyId, keyValue] = securityService_->generateApiKey(
            name, allowedEndpoints, expirationDays
        );
        
        nlohmann::json responseData = {
            {"status", "success"},
            {"api_key", {
                {"id", keyId},
                {"key", keyValue},
                {"name", name},
                {"message", "Store this key securely. It will not be shown again."}
            }}
        };
        sendSuccessResponse(response, responseData);
    }, UserRole::Admin);
}

SecurityMiddleware::HttpHandler SecurityMiddleware::createApiKeyListHandler() {
    return wrapHandlerWithRole([this](const HttpRequest& request, HttpResponse& response) {
        TraceGuard traceGuard("api_key_list");
        
        // 获取当前用户的API密钥列表
        auto apiKeys = securityService_->listApiKeys();
        
        nlohmann::json responseData = {
            {"status", "success"},
            {"api_keys", nlohmann::json::array()}
        };
        
        for (const auto& apiKey : apiKeys) {
            nlohmann::json keyInfo = {
                {"id", apiKey.keyId},
                {"name", apiKey.name}, 
                {"created_at", std::chrono::duration_cast<std::chrono::seconds>(apiKey.createdAt.time_since_epoch()).count()},
                {"expires_at", std::chrono::duration_cast<std::chrono::seconds>(apiKey.expiresAt.time_since_epoch()).count()},
                {"is_active", apiKey.isActive},
                // 不返回实际的密钥值，只返回前缀
                {"key_prefix", apiKey.hashedKey.substr(0, 8) + "..."}
            };
            responseData["api_keys"].push_back(keyInfo);
        }
        
        sendSuccessResponse(response, responseData);
    }, UserRole::Admin);
}

SecurityMiddleware::HttpHandler SecurityMiddleware::createApiKeyRevokeHandler() {
    return wrapHandlerWithRole([this](const HttpRequest& request, HttpResponse& response) {
        TraceGuard traceGuard("api_key_revoke");
        
        // 从URL路径中提取密钥ID（假设格式为 /api/keys/{keyId}/revoke）
        std::string path = request.path();
        size_t lastSlash = path.find_last_of('/');
        if (lastSlash == std::string::npos) {
            sendErrorResponse(response, 400, "Invalid API key ID");
            return;
        }
        
        size_t secondLastSlash = path.find_last_of('/', lastSlash - 1);
        if (secondLastSlash == std::string::npos) {
            sendErrorResponse(response, 400, "Invalid API key ID");
            return;
        }
        
        std::string keyId = path.substr(secondLastSlash + 1, lastSlash - secondLastSlash - 1);
        
        securityService_->revokeApiKey(keyId);
        
        nlohmann::json responseData = {
            {"status", "success"},
            {"message", "API key revoked successfully"}
        };
        sendSuccessResponse(response, responseData);
    }, UserRole::Admin);
}

std::string SecurityMiddleware::extractJwtToken(const HttpRequest& request) {
    std::string authorization = request.getHeader("Authorization");
    if (authorization.empty()) {
        return "";
    }
    
    const std::string bearerPrefix = "Bearer ";
    if (authorization.substr(0, bearerPrefix.length()) == bearerPrefix) {
        return authorization.substr(bearerPrefix.length());
    }
    
    return "";
}

std::string SecurityMiddleware::extractApiKey(const HttpRequest& request) {
    // 尝试从头部获取
    std::string apiKey = request.getHeader("X-API-Key");
    if (!apiKey.empty()) {
        return apiKey;
    }
    
    // 尝试从查询参数获取（简化处理，从query字符串中解析）
    std::string query = request.query();
    size_t pos = query.find("api_key=");
    if (pos != std::string::npos) {
        pos += 8; // "api_key="的长度
        size_t end = query.find('&', pos);
        if (end == std::string::npos) {
            end = query.length();
        }
        return query.substr(pos, end - pos);
    }
    
    return "";
}

std::string SecurityMiddleware::getClientIp(const HttpRequest& request) {
    // 首先检查X-Forwarded-For头部（代理环境）
    std::string forwardedFor = request.getHeader("X-Forwarded-For");
    if (!forwardedFor.empty()) {
        size_t commaPos = forwardedFor.find(',');
        if (commaPos != std::string::npos) {
            return forwardedFor.substr(0, commaPos);
        }
        return forwardedFor;
    }
    
    // 检查X-Real-IP头部
    std::string realIp = request.getHeader("X-Real-IP");
    if (!realIp.empty()) {
        return realIp;
    }
    
    // 返回直连IP（需要从连接信息获取，这里简化处理）
    return "127.0.0.1";
}

std::string SecurityMiddleware::getUserAgent(const HttpRequest& request) {
    return request.getHeader("User-Agent");
}

void SecurityMiddleware::sendAuthenticationError(HttpResponse& response, const std::string& message) {
    nlohmann::json errorData = {
        {"status", "error"},
        {"error_code", "AUTHENTICATION_REQUIRED"},
        {"message", message}
    };
    
    response.setStatusCode(HttpResponse::k401Unauthorized);
    response.addHeader("Content-Type", "application/json");
    response.setBody(errorData.dump());
}

void SecurityMiddleware::sendAuthorizationError(HttpResponse& response, const std::string& message) {
    nlohmann::json errorData = {
        {"status", "error"},
        {"error_code", "INSUFFICIENT_PERMISSIONS"},
        {"message", message}
    };
    
    response.setStatusCode(HttpResponse::k403Forbidden);
    response.addHeader("Content-Type", "application/json");
    response.setBody(errorData.dump());
}

void SecurityMiddleware::sendSuccessResponse(HttpResponse& response, const nlohmann::json& data) {
    response.setStatusCode(HttpResponse::k200Ok);
    response.addHeader("Content-Type", "application/json");
    response.setBody(data.dump());
}

void SecurityMiddleware::sendErrorResponse(HttpResponse& response, int statusCode, const std::string& message) {
    nlohmann::json errorData = {
        {"status", "error"},
        {"message", message}
    };
    
    // 映射状态码到枚举值
    HttpResponse::HttpStatusCode code;
    switch (statusCode) {
        case 400: code = HttpResponse::k400BadRequest; break;
        case 401: code = HttpResponse::k401Unauthorized; break;
        case 403: code = HttpResponse::k403Forbidden; break;
        case 404: code = HttpResponse::k404NotFound; break;
        case 500: code = HttpResponse::k500InternalError; break;
        case 503: code = HttpResponse::k503ServiceUnavailable; break;
        default: code = HttpResponse::k500InternalError; break;
    }
    
    response.setStatusCode(code);
    response.addHeader("Content-Type", "application/json");
    response.setBody(errorData.dump());
}

bool SecurityMiddleware::isValidJsonRequest(const HttpRequest& request) {
    std::string contentType = request.getHeader("Content-Type");
    return contentType.find("application/json") != std::string::npos;
}

std::optional<nlohmann::json> SecurityMiddleware::parseRequestBody(const HttpRequest& request) {
    try {
        return nlohmann::json::parse(request.body());
    } catch (const nlohmann::json::exception& e) {
        spdlog::warn("解析请求JSON失败: {}", e.what());
        return std::nullopt;
    }
}

} // namespace base
