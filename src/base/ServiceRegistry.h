#pragma once

#include "ServiceContainer.h"
#include "ServiceInterfaces.h"
#include "ServiceImplementations.h"

// 前向声明
class Config;

namespace service {

/**
 * @brief 服务注册器
 * 
 * 负责注册系统中的所有服务到依赖注入容器中
 */
class ServiceRegistry {
public:
    /**
     * @brief 注册所有核心服务
     * @param container 服务容器
     * @param config 配置对象（可选）
     */
    static void registerCoreServices(ServiceContainer& container, Config* config = nullptr);
    
    /**
     * @brief 注册认证服务
     * @param container 服务容器
     * @param config 配置对象（可选）
     */
    static void registerAuthService(ServiceContainer& container, Config* config = nullptr);
    
    /**
     * @brief 注册日志服务
     * @param container 服务容器
     * @param config 配置对象（可选）
     */
    static void registerLogService(ServiceContainer& container, Config* config = nullptr);
    
    /**
     * @brief 注册缓存服务
     * @param container 服务容器
     * @param config 配置对象（可选）
     */
    static void registerCacheService(ServiceContainer& container, Config* config = nullptr);
    
    /**
     * @brief 注册配置服务
     * @param container 服务容器
     * @param config 配置对象
     */
    static void registerConfigService(ServiceContainer& container, Config* config);
    
    /**
     * @brief 注册业务服务
     * @param container 服务容器
     * @param config 配置对象（可选）
     */
    static void registerBusinessServices(ServiceContainer& container, Config* config = nullptr);
    
    /**
     * @brief 获取默认配置的服务容器
     * @param configFile 配置文件路径（可选）
     * @return 配置好的服务容器
     */
    static std::unique_ptr<ServiceContainer> createDefaultContainer(
        const std::string& configFile = "config.json");
};

/**
 * @brief 配置服务实现
 * 
 * 适配现有的Config类到IConfigService接口
 */
class ConfigServiceAdapter : public IConfigService {
public:
    ConfigServiceAdapter(Config* config) : config_(config) {}
    
    // IService接口
    std::string getServiceName() const override { return "ConfigServiceAdapter"; }
    void initialize() override;
    void shutdown() override;
    
    // IConfigService接口
    std::string getValue(const std::string& key, const std::string& defaultValue = "") override;
    int getInt(const std::string& key, int defaultValue = 0) override;
    bool getBool(const std::string& key, bool defaultValue = false) override;
    double getDouble(const std::string& key, double defaultValue = 0.0) override;
    bool setValue(const std::string& key, const std::string& value) override;
    bool reload() override;
    bool save(const std::string& filePath = "") override;

private:
    Config* config_;
};

/**
 * @brief 用户认证业务服务实现
 * 
 * 使用依赖注入的认证服务和缓存服务
 */
class UserAuthBusinessService : public IBusinessService {
public:
    UserAuthBusinessService(std::shared_ptr<IAuthService> authService,
                           std::shared_ptr<ICacheService> cacheService = nullptr,
                           std::shared_ptr<ILogService> logService = nullptr);
    
    // IService接口
    std::string getServiceName() const override { return "UserAuthBusinessService"; }
    void initialize() override;
    void shutdown() override;
    
    // IBusinessService接口
    bool handleRequest(const HttpRequest& request, HttpResponse& response) override;
    std::future<bool> handleRequestAsync(const HttpRequest& request, HttpResponse& response) override;
    std::vector<std::string> getSupportedPaths() const override;
    std::vector<std::string> getSupportedMethods() const override;

private:
    /**
     * @brief 处理登录请求
     */
    bool handleLogin(const HttpRequest& request, HttpResponse& response);
    
    /**
     * @brief 处理token验证请求
     */
    bool handleValidateToken(const HttpRequest& request, HttpResponse& response);
    
    /**
     * @brief 处理token刷新请求
     */
    bool handleRefreshToken(const HttpRequest& request, HttpResponse& response);
    
    /**
     * @brief 处理登出请求
     */
    bool handleLogout(const HttpRequest& request, HttpResponse& response);
    
    /**
     * @brief 从请求中提取token
     */
    std::string extractToken(const HttpRequest& request);
    
    /**
     * @brief 设置JSON响应
     */
    void setJsonResponse(HttpResponse& response, int statusCode, 
                        const std::string& message, const std::string& data = "");
    
    std::shared_ptr<IAuthService> authService_;
    std::shared_ptr<ICacheService> cacheService_;
    std::shared_ptr<ILogService> logService_;
};

} // namespace service
