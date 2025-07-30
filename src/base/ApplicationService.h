#pragma once

#include "ServiceContainer.h"
#include "UserAuthService.h"
#include "MetricsService.h"
#include "HttpMetricsMiddleware.h"
#include "EnhancedHttpTracingMiddleware.h"
#include "OpenTelemetryManager.h"
#include "ConfigWatchService.h"
#include "HotReloadableConfig.h"
#include "../net/HttpRequest.h"
#include "../net/HttpResponse.h"
#include "../net/HttpCompressionMiddleware.h"
#include <memory>

namespace base {

/**
 * @brief 应用服务类
 * 
 * 这个类负责协调各种业务服务，处理HTTP请求的业务逻辑
 * 它是网络层和业务层之间的桥梁
 */
class ApplicationService {
public:
    explicit ApplicationService(std::shared_ptr<ServiceContainer> container);
    ~ApplicationService() = default;

    // 禁止拷贝和移动
    ApplicationService(const ApplicationService&) = delete;
    ApplicationService& operator=(const ApplicationService&) = delete;
    ApplicationService(ApplicationService&&) = delete;
    ApplicationService& operator=(ApplicationService&&) = delete;

    /**
     * @brief 初始化应用服务（包括热重载功能）
     * @param configPath 配置文件路径
     * @return 是否初始化成功
     */
    bool initialize(const std::string& configPath);

    /**
     * @brief 启动热重载配置监控
     */
    void startConfigWatch();

    /**
     * @brief 停止热重载配置监控
     */
    void stopConfigWatch();

    /**
     * @brief 处理登录请求
     * @param req HTTP请求对象
     * @param resp HTTP响应对象指针
     */
    void handleLogin(const HttpRequest& req, HttpResponse* resp);

    /**
     * @brief 处理主页请求
     * @param req HTTP请求对象
     * @param resp HTTP响应对象指针
     */
    void handleHomepage(const HttpRequest& req, HttpResponse* resp);

    /**
     * @brief 处理Hello请求
     * @param req HTTP请求对象
     * @param resp HTTP响应对象指针
     */
    void handleHello(const HttpRequest& req, HttpResponse* resp);

    /**
     * @brief 处理指标请求
     * @param req HTTP请求对象
     * @param resp HTTP响应对象指针
     */
    void handleMetrics(const HttpRequest& req, HttpResponse* resp);

    /**
     * @brief 获取增强追踪中间件
     * @return 增强追踪中间件的共享指针
     */
    std::shared_ptr<EnhancedHttpTracingMiddleware> getTracingMiddleware() const {
        return tracingMiddleware_;
    }

    /**
     * @brief 获取OpenTelemetry管理器
     * @return OpenTelemetry管理器的共享指针
     */
    std::shared_ptr<trace::OpenTelemetryManager> getTracingManager() const {
        return tracingManager_;
    }

    /**
     * @brief 获取指标中间件
     * @return 指标中间件的共享指针
     */
    std::shared_ptr<HttpMetricsMiddleware> getMetricsMiddleware() const {
        return metricsMiddleware_;
    }

    /**
     * @brief 获取压缩中间件
     * @return 压缩中间件的共享指针
     */
    std::shared_ptr<net::HttpCompressionMiddleware> getCompressionMiddleware() const {
        return compressionMiddleware_;
    }

private:
    std::shared_ptr<ServiceContainer> container_;
    std::shared_ptr<IUserAuthService> userAuthService_;
    std::shared_ptr<MetricsService> metricsService_;
    std::shared_ptr<HttpMetricsMiddleware> metricsMiddleware_;
    std::shared_ptr<EnhancedHttpTracingMiddleware> tracingMiddleware_;
    std::shared_ptr<trace::OpenTelemetryManager> tracingManager_;
    std::shared_ptr<net::HttpCompressionMiddleware> compressionMiddleware_;
    
    // 热重载相关组件
    std::unique_ptr<HotReloadableConfig> hotConfig_;
    std::unique_ptr<ConfigWatchService> configWatchService_;

    void initializeServices();
    void onConfigChanged(const ::Config& newConfig);
};

} // namespace base
