#pragma once

#include <memory>
#include <unordered_map>
#include <typeindex>
#include <functional>
#include <string>
#include <any>
#include <mutex>
#include <stdexcept>

namespace service {

/**
 * @brief 服务接口基类
 * 所有注册到容器的服务都应该继承此接口
 */
class IService {
public:
    virtual ~IService() = default;
    
    /**
     * @brief 获取服务名称
     */
    virtual std::string getServiceName() const = 0;
    
    /**
     * @brief 初始化服务
     */
    virtual void initialize() {}
    
    /**
     * @brief 停止服务
     */
    virtual void shutdown() {}
};

/**
 * @brief 服务生命周期枚举
 */
enum class ServiceLifetime {
    Singleton,  // 单例，整个应用程序生命周期中只有一个实例
    Transient,  // 瞬时，每次请求都创建新实例
    Scoped      // 作用域，在特定作用域内是单例
};

/**
 * @brief 服务工厂函数类型
 */
template<typename T>
using ServiceFactory = std::function<std::shared_ptr<T>()>;

/**
 * @brief 依赖注入容器
 * 
 * 支持服务注册、解析和生命周期管理
 */
class ServiceContainer {
public:
    /**
     * @brief 注册服务
     * @tparam TInterface 服务接口类型
     * @tparam TImplementation 服务实现类型
     * @param lifetime 服务生命周期
     * @param name 服务名称（可选）
     */
    template<typename TInterface, typename TImplementation>
    void registerService(ServiceLifetime lifetime = ServiceLifetime::Singleton, 
                        const std::string& name = "") {
        static_assert(std::is_base_of_v<TInterface, TImplementation>, 
                      "TImplementation must inherit from TInterface");
        
        std::lock_guard<std::mutex> lock(mutex_);
        
        std::string serviceName = name.empty() ? typeid(TInterface).name() : name;
        
        ServiceRegistration registration;
        registration.lifetime = lifetime;
        registration.factory = [this]() -> std::any {
            return std::static_pointer_cast<TInterface>(
                std::make_shared<TImplementation>()
            );
        };
        registration.typeName = typeid(TInterface).name();
        
        services_[typeid(TInterface)] = registration;
        if (!name.empty()) {
            serviceNames_.emplace(serviceName, typeid(TInterface));
        }
    }
    
    /**
     * @brief 注册服务工厂
     * @tparam TInterface 服务接口类型
     * @param factory 工厂函数
     * @param lifetime 服务生命周期
     * @param name 服务名称（可选）
     */
    template<typename TInterface>
    void registerFactory(ServiceFactory<TInterface> factory,
                        ServiceLifetime lifetime = ServiceLifetime::Singleton,
                        const std::string& name = "") {
        std::lock_guard<std::mutex> lock(mutex_);
        
        std::string serviceName = name.empty() ? typeid(TInterface).name() : name;
        
        ServiceRegistration registration;
        registration.lifetime = lifetime;
        registration.factory = [factory]() -> std::any {
            return factory();
        };
        registration.typeName = typeid(TInterface).name();
        
        services_[typeid(TInterface)] = registration;
        if (!name.empty()) {
            serviceNames_.emplace(serviceName, typeid(TInterface));
        }
    }
    
    /**
     * @brief 解析服务
     * @tparam T 服务类型
     * @return 服务实例
     */
    template<typename T>
    std::shared_ptr<T> resolve() {
        std::lock_guard<std::mutex> lock(mutex_);
        return resolveInternal<T>(typeid(T));
    }
    
    /**
     * @brief 根据名称解析服务
     * @tparam T 服务类型
     * @param name 服务名称
     * @return 服务实例
     */
    template<typename T>
    std::shared_ptr<T> resolve(const std::string& name) {
        std::lock_guard<std::mutex> lock(mutex_);
        
        auto nameIt = serviceNames_.find(name);
        if (nameIt == serviceNames_.end()) {
            throw std::runtime_error("Service with name '" + name + "' not found");
        }
        
        return resolveInternal<T>(nameIt->second);
    }
    
    /**
     * @brief 检查服务是否已注册
     * @tparam T 服务类型
     * @return 是否已注册
     */
    template<typename T>
    bool isRegistered() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return services_.find(typeid(T)) != services_.end();
    }
    
    /**
     * @brief 检查服务是否已注册（根据名称）
     * @param name 服务名称
     * @return 是否已注册
     */
    bool isRegistered(const std::string& name) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return serviceNames_.find(name) != serviceNames_.end();
    }
    
    /**
     * @brief 获取所有已注册的服务名称
     */
    std::vector<std::string> getRegisteredServices() const {
        std::lock_guard<std::mutex> lock(mutex_);
        
        std::vector<std::string> names;
        for (const auto& pair : serviceNames_) {
            names.push_back(pair.first);
        }
        return names;
    }
    
    /**
     * @brief 清除所有服务
     */
    void clear() {
        std::lock_guard<std::mutex> lock(mutex_);
        singletons_.clear();
        services_.clear();
        serviceNames_.clear();
    }
    
    /**
     * @brief 初始化所有服务
     */
    void initializeServices() {
        std::lock_guard<std::mutex> lock(mutex_);
        
        for (const auto& pair : services_) {
            if (pair.second.lifetime == ServiceLifetime::Singleton) {
                auto instance = resolveInternal<IService>(pair.first);
                if (instance) {
                    instance->initialize();
                }
            }
        }
    }
    
    /**
     * @brief 停止所有服务
     */
    void shutdownServices() {
        std::lock_guard<std::mutex> lock(mutex_);
        
        for (auto& pair : singletons_) {
            try {
                auto service = std::any_cast<std::shared_ptr<IService>>(pair.second);
                if (service) {
                    service->shutdown();
                }
            } catch (const std::bad_any_cast&) {
                // 忽略非IService类型的服务
            }
        }
    }

private:
    struct ServiceRegistration {
        ServiceLifetime lifetime;
        std::function<std::any()> factory;
        std::string typeName;
    };
    
    template<typename T>
    std::shared_ptr<T> resolveInternal(const std::type_index& typeIndex) {
        auto it = services_.find(typeIndex);
        if (it == services_.end()) {
            throw std::runtime_error(std::string("Service of type '") +
                                   typeIndex.name() + "' not registered");
        }
        
        const auto& registration = it->second;
        
        switch (registration.lifetime) {
            case ServiceLifetime::Singleton: {
                auto singletonIt = singletons_.find(typeIndex);
                if (singletonIt != singletons_.end()) {
                    return std::any_cast<std::shared_ptr<T>>(singletonIt->second);
                }
                
                auto instance = std::any_cast<std::shared_ptr<T>>(registration.factory());
                singletons_[typeIndex] = instance;
                return instance;
            }
            
            case ServiceLifetime::Transient: {
                return std::any_cast<std::shared_ptr<T>>(registration.factory());
            }
            
            case ServiceLifetime::Scoped: {
                // 暂时按单例处理，后续可以扩展作用域管理
                auto singletonIt = singletons_.find(typeIndex);
                if (singletonIt != singletons_.end()) {
                    return std::any_cast<std::shared_ptr<T>>(singletonIt->second);
                }
                
                auto instance = std::any_cast<std::shared_ptr<T>>(registration.factory());
                singletons_[typeIndex] = instance;
                return instance;
            }
        }
        
        throw std::runtime_error("Unknown service lifetime");
    }
    
    mutable std::mutex mutex_;
    std::unordered_map<std::type_index, ServiceRegistration> services_;
    std::unordered_map<std::type_index, std::any> singletons_;
    std::unordered_map<std::string, std::type_index> serviceNames_;
};

/**
 * @brief 全局服务容器实例
 */
inline ServiceContainer& getGlobalContainer() {
    static ServiceContainer instance;
    return instance;
}

} // namespace service
