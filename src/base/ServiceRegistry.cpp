#include "ServiceRegistry.h"
#include "Config.h"
#include <spdlog/spdlog.h>
#include <nlohmann/json.hpp>

namespace service {

// =============================================================================
// ServiceRegistry 实现
// =============================================================================

void ServiceRegistry::registerCoreServices(ServiceContainer& container, Config* config) {
    registerAuthService(container, config);
    registerLogService(container, config);
    registerCacheService(container, config);
    
    if (config) {
        registerConfigService(container, config);
    }
    
    registerBusinessServices(container, config);
    
    spdlog::info("All core services registered successfully");
}

void ServiceRegistry::registerAuthService(ServiceContainer& container, Config* config) {
    container.registerService<IAuthService, SimpleAuthService>(
        ServiceLifetime::Singleton, "auth"
    );
    spdlog::info("Auth service registered");
}

void ServiceRegistry::registerLogService(ServiceContainer& container, Config* config) {
    container.registerService<ILogService, SimpleLogService>(
        ServiceLifetime::Singleton, "log"
    );
    spdlog::info("Log service registered");
}

void ServiceRegistry::registerCacheService(ServiceContainer& container, Config* config) {
    container.registerService<ICacheService, SimpleMemoryCacheService>(
        ServiceLifetime::Singleton, "cache"
    );
    spdlog::info("Cache service registered");
}

void ServiceRegistry::registerConfigService(ServiceContainer& container, Config* config) {
    container.registerFactory<IConfigService>(
        [config]() -> std::shared_ptr<IConfigService> {
            return std::make_shared<ConfigServiceAdapter>(config);
        },
        ServiceLifetime::Singleton,
        "config"
    );
    spdlog::info("Config service registered");
}

void ServiceRegistry::registerBusinessServices(ServiceContainer& container, Config* config) {
    // 注册用户认证业务服务，使用依赖注入
    container.registerFactory<IBusinessService>(
        [&container]() -> std::shared_ptr<IBusinessService> {
            auto authService = container.resolve<IAuthService>();
            auto cacheService = container.resolve<ICacheService>();
            auto logService = container.resolve<ILogService>();
            
            return std::make_shared<UserAuthBusinessService>(
                authService, cacheService, logService
            );
        },
        ServiceLifetime::Singleton,
        "user_auth_business"
    );
    
    spdlog::info("Business services registered");
}

std::unique_ptr<ServiceContainer> ServiceRegistry::createDefaultContainer(
    const std::string& configFile) {
    
    auto container = std::make_unique<ServiceContainer>();
    
    // 加载配置（如果文件存在）
    Config* config = nullptr;
    std::unique_ptr<Config> configPtr;
    
    if (!configFile.empty()) {
        try {
            configPtr = std::make_unique<Config>(configFile);
            config = configPtr.get();
            spdlog::info("Configuration loaded from: {}", configFile);
        } catch (const std::exception& e) {
            spdlog::warn("Failed to load config from {}: {}", configFile, e.what());
        }
    }
    
    // 注册所有服务
    registerCoreServices(*container, config);
    
    // 初始化所有服务
    container->initializeServices();
    
    return container;
}

// =============================================================================
// ConfigServiceAdapter 实现
// =============================================================================

void ConfigServiceAdapter::initialize() {
    spdlog::info("ConfigServiceAdapter initialized");
}

void ConfigServiceAdapter::shutdown() {
    spdlog::info("ConfigServiceAdapter shutdown");
}

std::string ConfigServiceAdapter::getValue(const std::string& key, const std::string& defaultValue) {
    if (!config_) {
        return defaultValue;
    }
    
    // 将key转换为Config类期望的格式
    // 假设key是点分隔的路径，如 "server.port"
    try {
        return config_->getValue(key, defaultValue);
    } catch (const std::exception&) {
        return defaultValue;
    }
}

int ConfigServiceAdapter::getInt(const std::string& key, int defaultValue) {
    std::string value = getValue(key, std::to_string(defaultValue));
    try {
        return std::stoi(value);
    } catch (const std::exception&) {
        return defaultValue;
    }
}

bool ConfigServiceAdapter::getBool(const std::string& key, bool defaultValue) {
    std::string value = getValue(key, defaultValue ? "true" : "false");
    std::transform(value.begin(), value.end(), value.begin(), ::tolower);
    return value == "true" || value == "1" || value == "yes" || value == "on";
}

double ConfigServiceAdapter::getDouble(const std::string& key, double defaultValue) {
    std::string value = getValue(key, std::to_string(defaultValue));
    try {
        return std::stod(value);
    } catch (const std::exception&) {
        return defaultValue;
    }
}

bool ConfigServiceAdapter::setValue(const std::string& key, const std::string& value) {
    if (!config_) {
        return false;
    }
    
    try {
        config_->setValue(key, value);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

bool ConfigServiceAdapter::reload() {
    if (!config_) {
        return false;
    }
    
    try {
        config_->reload();
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

bool ConfigServiceAdapter::save(const std::string& filePath) {
    if (!config_) {
        return false;
    }
    
    try {
        config_->saveToFile(filePath.empty() ? "config.json" : filePath);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

// =============================================================================
// UserAuthBusinessService 实现
// =============================================================================

UserAuthBusinessService::UserAuthBusinessService(
    std::shared_ptr<IAuthService> authService,
    std::shared_ptr<ICacheService> cacheService,
    std::shared_ptr<ILogService> logService)
    : authService_(authService)
    , cacheService_(cacheService)
    , logService_(logService) {
    
    if (!authService_) {
        throw std::invalid_argument("Auth service cannot be null");
    }
}

void UserAuthBusinessService::initialize() {
    if (logService_) {
        logService_->log(ILogService::LogLevel::Info, 
                        "UserAuthBusinessService initialized", "BusinessService");
    }
    spdlog::info("UserAuthBusinessService initialized");
}

void UserAuthBusinessService::shutdown() {
    if (logService_) {
        logService_->log(ILogService::LogLevel::Info, 
                        "UserAuthBusinessService shutdown", "BusinessService");
    }
    spdlog::info("UserAuthBusinessService shutdown");
}

bool UserAuthBusinessService::handleRequest(const HttpRequest& request, HttpResponse& response) {
    auto startTime = std::chrono::high_resolution_clock::now();
    
    std::string path = request.path();
    HttpRequest::Method method = request.method();
    
    bool result = false;
    
    if (method == HttpRequest::kPost && path == "/api/auth/login") {
        result = handleLogin(request, response);
    } else if (method == HttpRequest::kPost && path == "/api/auth/validate") {
        result = handleValidateToken(request, response);
    } else if (method == HttpRequest::kPost && path == "/api/auth/refresh") {
        result = handleRefreshToken(request, response);
    } else if (method == HttpRequest::kPost && path == "/api/auth/logout") {
        result = handleLogout(request, response);
    } else {
        setJsonResponse(response, 404, "Endpoint not found");
        result = false;
    }
    
    // 记录请求日志
    if (logService_) {
        auto endTime = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(
            endTime - startTime).count();
        logService_->logRequest(request, response, static_cast<int>(duration));
    }
    
    return result;
}

std::future<bool> UserAuthBusinessService::handleRequestAsync(
    const HttpRequest& request, HttpResponse& response) {
    
    // 使用默认的异步实现
    return IBusinessService::handleRequestAsync(request, response);
}

std::vector<std::string> UserAuthBusinessService::getSupportedPaths() const {
    return {
        "/api/auth/login",
        "/api/auth/validate", 
        "/api/auth/refresh",
        "/api/auth/logout"
    };
}

std::vector<std::string> UserAuthBusinessService::getSupportedMethods() const {
    return {"POST"};
}

bool UserAuthBusinessService::handleLogin(const HttpRequest& request, HttpResponse& response) {
    try {
        // 解析JSON请求体
        nlohmann::json requestJson = nlohmann::json::parse(request.body());
        
        std::string username = requestJson.value("username", "");
        std::string password = requestJson.value("password", "");
        
        if (username.empty() || password.empty()) {
            setJsonResponse(response, 400, "Username and password are required");
            return false;
        }
        
        // 执行认证
        auto authResult = authService_->authenticate(username, password);
        
        if (authResult.success) {
            nlohmann::json responseData;
            responseData["token"] = authResult.token;
            responseData["user_id"] = authResult.userId;
            responseData["expires_in"] = authResult.expiresIn;
            
            // 缓存用户会话信息（如果有缓存服务）
            if (cacheService_) {
                std::string cacheKey = "session:" + authResult.token;
                nlohmann::json sessionData;
                sessionData["user_id"] = authResult.userId;
                sessionData["username"] = username;
                cacheService_->set(cacheKey, sessionData.dump(), authResult.expiresIn);
            }
            
            setJsonResponse(response, 200, authResult.message, responseData.dump());
        } else {
            setJsonResponse(response, 401, authResult.message);
        }
        
        return authResult.success;
        
    } catch (const std::exception& e) {
        setJsonResponse(response, 400, "Invalid JSON format");
        return false;
    }
}

bool UserAuthBusinessService::handleValidateToken(const HttpRequest& request, HttpResponse& response) {
    std::string token = extractToken(request);
    if (token.empty()) {
        setJsonResponse(response, 400, "Token is required");
        return false;
    }
    
    auto userInfo = authService_->validateToken(token);
    if (userInfo) {
        nlohmann::json responseData;
        responseData["user_id"] = userInfo->id;
        responseData["username"] = userInfo->username;
        responseData["email"] = userInfo->email;
        responseData["roles"] = userInfo->roles;
        
        setJsonResponse(response, 200, "Token is valid", responseData.dump());
        return true;
    } else {
        setJsonResponse(response, 401, "Invalid or expired token");
        return false;
    }
}

bool UserAuthBusinessService::handleRefreshToken(const HttpRequest& request, HttpResponse& response) {
    std::string token = extractToken(request);
    if (token.empty()) {
        setJsonResponse(response, 400, "Token is required");
        return false;
    }
    
    auto authResult = authService_->refreshToken(token);
    if (authResult.success) {
        nlohmann::json responseData;
        responseData["token"] = authResult.token;
        responseData["expires_in"] = authResult.expiresIn;
        
        setJsonResponse(response, 200, authResult.message, responseData.dump());
        return true;
    } else {
        setJsonResponse(response, 401, authResult.message);
        return false;
    }
}

bool UserAuthBusinessService::handleLogout(const HttpRequest& request, HttpResponse& response) {
    std::string token = extractToken(request);
    if (token.empty()) {
        setJsonResponse(response, 400, "Token is required");
        return false;
    }
    
    bool success = authService_->logout(token);
    
    // 从缓存中删除会话信息（如果有缓存服务）
    if (cacheService_) {
        std::string cacheKey = "session:" + token;
        cacheService_->remove(cacheKey);
    }
    
    if (success) {
        setJsonResponse(response, 200, "Logout successful");
        return true;
    } else {
        setJsonResponse(response, 401, "Invalid token");
        return false;
    }
}

std::string UserAuthBusinessService::extractToken(const HttpRequest& request) {
    // 从Authorization header中提取token
    std::string authHeader = request.getHeader("Authorization");
    if (authHeader.substr(0, 7) == "Bearer ") {
        return authHeader.substr(7);
    }
    
    // 从JSON body中提取token
    try {
        nlohmann::json requestJson = nlohmann::json::parse(request.body());
        return requestJson.value("token", "");
    } catch (const std::exception&) {
        return "";
    }
}

void UserAuthBusinessService::setJsonResponse(HttpResponse& response, int statusCode, 
                                             const std::string& message, const std::string& data) {
    HttpResponse::HttpStatusCode status;
    switch (statusCode) {
        case 200: status = HttpResponse::k200Ok; break;
        case 400: status = HttpResponse::k400BadRequest; break;
        case 401: status = HttpResponse::k401Unauthorized; break;
        case 404: status = HttpResponse::k404NotFound; break;
        case 500: status = HttpResponse::k500InternalError; break;
        default: status = HttpResponse::k200Ok; break;
    }
    
    response.setStatusCode(status);
    response.setContentType("application/json");
    
    nlohmann::json responseJson;
    responseJson["message"] = message;
    responseJson["timestamp"] = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    
    if (!data.empty()) {
        try {
            responseJson["data"] = nlohmann::json::parse(data);
        } catch (const std::exception&) {
            responseJson["data"] = data;
        }
    }
    
    response.setBody(responseJson.dump(2));
}

} // namespace service
