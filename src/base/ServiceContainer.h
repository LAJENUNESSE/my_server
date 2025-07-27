#pragma once

#include <memory>
#include <unordered_map>
#include <string>
#include <typeinfo>
#include <typeindex>
#include <functional>
#include <stdexcept>

// 前向声明全局Config类
class Config;

namespace base {

/**
 * @brief 简单的依赖注入容器
 * 
 * 该容器用于管理应用程序中各种服务的生命周期和依赖关系。
 * 支持单例模式和工厂模式的服务注册。
 */
class ServiceContainer {
public:
    ServiceContainer() = default;
    ~ServiceContainer() = default;

    // 禁止拷贝和移动
    ServiceContainer(const ServiceContainer&) = delete;
    ServiceContainer& operator=(const ServiceContainer&) = delete;
    ServiceContainer(ServiceContainer&&) = delete;
    ServiceContainer& operator=(ServiceContainer&&) = delete;

    /**
     * @brief 注册单例服务
     * @tparam T 服务类型
     * @param service 服务实例
     */
    template<typename T>
    void registerSingleton(std::shared_ptr<T> service) {
        std::type_index typeIdx(typeid(T));
        services_[typeIdx] = service;
    }

    /**
     * @brief 注册工厂函数
     * @tparam T 服务类型
     * @param factory 创建服务实例的工厂函数
     */
    template<typename T>
    void registerFactory(std::function<std::shared_ptr<T>()> factory) {
        std::type_index typeIdx(typeid(T));
        factories_[typeIdx] = [factory]() -> std::shared_ptr<void> {
            return std::static_pointer_cast<void>(factory());
        };
    }

    /**
     * @brief 获取服务实例
     * @tparam T 服务类型
     * @return 服务实例的共享指针
     * @throws std::runtime_error 如果服务未注册
     */
    template<typename T>
    std::shared_ptr<T> getService() {
        std::type_index typeIdx(typeid(T));
        
        // 首先尝试从已注册的单例中获取
        auto it = services_.find(typeIdx);
        if (it != services_.end()) {
            return std::static_pointer_cast<T>(it->second);
        }
        
        // 然后尝试从工厂创建
        auto factoryIt = factories_.find(typeIdx);
        if (factoryIt != factories_.end()) {
            auto service = std::static_pointer_cast<T>(factoryIt->second());
            // 缓存工厂创建的服务实例
            services_[typeIdx] = service;
            return service;
        }
        
        throw std::runtime_error("Service not registered: " + std::string(typeid(T).name()));
    }

    /**
     * @brief 检查服务是否已注册
     * @tparam T 服务类型
     * @return true 如果服务已注册
     */
    template<typename T>
    bool hasService() const {
        std::type_index typeIdx(typeid(T));
        return services_.find(typeIdx) != services_.end() || 
               factories_.find(typeIdx) != factories_.end();
    }

    /**
     * @brief 清空所有服务
     */
    void clear() {
        services_.clear();
        factories_.clear();
    }

    /**
     * @brief 配置变更通知
     * @param newConfig 新的配置对象
     */
    void onConfigurationChanged(const ::Config& newConfig);

private:
    // 存储已注册的服务实例
    std::unordered_map<std::type_index, std::shared_ptr<void>> services_;
    
    // 存储服务工厂函数
    std::unordered_map<std::type_index, std::function<std::shared_ptr<void>()>> factories_;
};

} // namespace base
