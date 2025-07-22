/**
 * @brief 最小化依赖注入演示
 * 演示核心DI容器功能，不涉及复杂的服务注册
 */

#include "base/ServiceContainer.h"
#include "base/ServiceInterfaces.h"
#include "base/BasicServiceImplementations.h"
#include <iostream>

using namespace service;

int main() {
    std::cout << "=== 依赖注入系统演示 ===\n\n";
    
    try {
        // 获取全局服务容器
        auto& container = getGlobalContainer();
        
        // 注册服务
        std::cout << "1. 注册服务\n";
        container.registerService<IAuthService, BasicAuthService>(ServiceLifetime::Singleton);
        container.registerService<ILogService, BasicLogService>(ServiceLifetime::Singleton);
        container.registerService<ICacheService, BasicCacheService>(ServiceLifetime::Singleton);
        std::cout << "   ✓ 认证服务已注册\n";
        std::cout << "   ✓ 日志服务已注册\n";
        std::cout << "   ✓ 缓存服务已注册\n\n";
        
        // 解析服务
        std::cout << "2. 解析服务\n";
        auto authService = container.resolve<IAuthService>();
        auto logService = container.resolve<ILogService>();
        auto cacheService = container.resolve<ICacheService>();
        std::cout << "   ✓ 服务解析成功\n\n";
        
        // 测试认证服务
        std::cout << "=== 认证服务测试 ===\n";
        auto authResult = authService->authenticate("admin", "password123");
        if (authResult.success) {
            std::cout << "✓ 认证成功，Token: " << authResult.token << "\n";
            
            auto userInfo = authService->validateToken(authResult.token);
            std::cout << "✓ Token验证: " << (userInfo != nullptr ? "有效" : "无效") << "\n";
            
            bool logoutResult = authService->logout(authResult.token);
            std::cout << "✓ 登出结果: " << (logoutResult ? "成功" : "失败") << "\n";
        } else {
            std::cout << "✗ 认证失败: " << authResult.message << "\n";
        }
        
        // 测试日志服务
        std::cout << "\n=== 日志服务测试 ===\n";
        logService->log(ILogService::LogLevel::Info, "系统启动", "Main");
        logService->log(ILogService::LogLevel::Warning, "配置文件缺失", "Config");
        logService->log(ILogService::LogLevel::Error, "连接数据库失败", "Database");
        std::cout << "✓ 日志记录完成\n";
        
        // 测试缓存服务
        std::cout << "\n=== 缓存服务测试 ===\n";
        cacheService->set("user:1001", "张三");
        cacheService->set("user:1002", "李四", 60); // 60秒TTL
        
        auto value1 = cacheService->get("user:1001");
        auto value2 = cacheService->get("user:1002");
        auto value3 = cacheService->get("user:1003"); // 不存在的key
        
        std::cout << "✓ 缓存测试:\n";
        std::cout << "  user:1001 = " << (value1.empty() ? "未找到" : value1) << "\n";
        std::cout << "  user:1002 = " << (value2.empty() ? "未找到" : value2) << "\n";
        std::cout << "  user:1003 = " << (value3.empty() ? "未找到" : value3) << "\n";
        
        bool removed = cacheService->remove("user:1001");
        std::cout << "  删除 user:1001: " << (removed ? "成功" : "失败") << "\n";
        
        bool cleared = cacheService->clear();
        std::cout << "  清空缓存: " << (cleared ? "成功" : "失败") << "\n";
        
        auto stats = cacheService->getStats();
        std::cout << "  缓存统计: " << stats["total_keys"] << " 个键\n";
        
        // 测试服务单例特性
        std::cout << "\n=== 单例测试 ===\n";
        auto authService2 = container.resolve<IAuthService>();
        auto logService2 = container.resolve<ILogService>();
        auto cacheService2 = container.resolve<ICacheService>();
        
        std::cout << "✓ 单例验证:\n";
        std::cout << "  认证服务: " << (authService == authService2 ? "相同实例" : "不同实例") << "\n";
        std::cout << "  日志服务: " << (logService == logService2 ? "相同实例" : "不同实例") << "\n";
        std::cout << "  缓存服务: " << (cacheService == cacheService2 ? "相同实例" : "不同实例") << "\n";
        
        std::cout << "\n=== 依赖注入演示完成 ===\n";
        std::cout << "✓ 服务容器工作正常\n";
        std::cout << "✓ 服务生命周期管理正确\n";
        std::cout << "✓ 类型安全的服务解析\n";
        
    } catch (const std::exception& e) {
        std::cerr << "错误: " << e.what() << std::endl;
        return 1;
    }
    
    return 0;
}
