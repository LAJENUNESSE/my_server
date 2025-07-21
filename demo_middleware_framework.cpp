#include "middleware/Middleware.h"
#include "http/HttpRequest.h"
#include "http/HttpResponse.h"
#include <iostream>
#include <vector>
#include <memory>

using namespace middleware;

// 演示如何使用中间件框架
int main() {
    std::cout << "=== 中间件框架演示程序 ===" << std::endl;
    
    // 创建中间件上下文
    MiddlewareContext context;
    
    std::cout << "\n1. 测试中间件上下文功能：" << std::endl;
    
    // 测试上下文数据存储
    context.setData("user_id", "12345");
    context.setData("session_id", "session_abc123");
    context.setData("request_id", "req_789");
    
    std::cout << "存储的数据：" << std::endl;
    for (const auto& key : context.getAllKeys()) {
        std::cout << "  " << key << " = " << context.getData(key) << std::endl;
    }
    
    std::cout << "\n2. 中间件执行结果演示：" << std::endl;
    
    // 测试枚举值
    std::cout << "MiddlewareResult::CONTINUE = " 
              << static_cast<int>(MiddlewareResult::CONTINUE) << std::endl;
    std::cout << "MiddlewareResult::SKIP_REMAINING = " 
              << static_cast<int>(MiddlewareResult::SKIP_REMAINING) << std::endl;
    std::cout << "MiddlewareResult::STOP = " 
              << static_cast<int>(MiddlewareResult::STOP) << std::endl;
    
    std::cout << "\n3. 基础中间件类演示：" << std::endl;
    
    // 创建一个简单的自定义中间件
    class DemoMiddleware : public BaseMiddleware {
    public:
        DemoMiddleware() : BaseMiddleware("Demo", 50) {}
        
        MiddlewareResult execute(
            const HttpRequest& request,
            HttpResponse& response,
            MiddlewareContext& context
        ) override {
            std::cout << "  [" << getName() << "] 中间件执行 (优先级: " 
                      << getPriority() << ")" << std::endl;
            
            // 在上下文中存储一些信息
            context.setData("demo_executed", "true");
            context.setData("demo_time", "2024-01-01 12:00:00");
            
            return MiddlewareResult::CONTINUE;
        }
    };
    
    // 测试自定义中间件
    DemoMiddleware demo;
    std::cout << "中间件名称: " << demo.getName() << std::endl;
    std::cout << "中间件优先级: " << demo.getPriority() << std::endl;
    
    std::cout << "\n4. 中间件上下文操作演示：" << std::endl;
    
    // 测试数据检查和删除
    std::cout << "session_id 存在: " << (context.hasData("session_id") ? "是" : "否") << std::endl;
    std::cout << "删除 session_id..." << std::endl;
    context.removeData("session_id");
    std::cout << "session_id 存在: " << (context.hasData("session_id") ? "是" : "否") << std::endl;
    
    std::cout << "\n剩余数据键数量: " << context.getAllKeys().size() << std::endl;
    
    std::cout << "\n5. 默认值测试：" << std::endl;
    std::cout << "不存在的键 'nonexistent' 默认值: " 
              << context.getData("nonexistent", "default_value") << std::endl;
    
    std::cout << "\n6. 清空所有数据：" << std::endl;
    context.clearData();
    std::cout << "清空后键数量: " << context.getAllKeys().size() << std::endl;
    
    std::cout << "\n=== 中间件框架核心功能演示完成 ===" << std::endl;
    std::cout << "\n框架特性说明：" << std::endl;
    std::cout << "✓ 中间件上下文数据管理" << std::endl;
    std::cout << "✓ 基础中间件抽象类" << std::endl;
    std::cout << "✓ 中间件执行结果枚举" << std::endl;
    std::cout << "✓ 优先级系统" << std::endl;
    std::cout << "✓ 扩展性设计" << std::endl;
    
    std::cout << "\n注意：完整的中间件实现（CORS、认证、限流等）需要与实际HTTP" << std::endl;
    std::cout << "     请求/响应类集成。本演示展示了核心框架结构。" << std::endl;
    
    return 0;
}
