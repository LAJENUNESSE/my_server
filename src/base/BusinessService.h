#pragma once

#include "http/HttpRequest.h"
#include "http/HttpResponse.h"
#include <functional>
#include <memory>
#include <chrono>
#include <thread>

/**
 * @brief 业务服务基类
 * 
 * 所有业务逻辑都应该继承此类，确保业务处理与I/O线程分离
 */
class BusinessService {
public:
    virtual ~BusinessService() = default;
    
    /**
     * @brief 处理业务请求
     * @param request HTTP请求
     * @param response HTTP响应
     * @return 处理是否成功
     */
    virtual bool handleRequest(const HttpRequest& request, HttpResponse& response) = 0;
    
    /**
     * @brief 获取服务名称
     */
    virtual std::string getServiceName() const = 0;
    
protected:
    /**
     * @brief 模拟耗时操作
     * @param milliseconds 延迟毫秒数
     */
    void simulateBusinessDelay(int milliseconds) {
        std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
    }
};

/**
 * @brief 用户认证服务
 */
class UserAuthService : public BusinessService {
public:
    bool handleRequest(const HttpRequest& request, HttpResponse& response) override;
    std::string getServiceName() const override { return "UserAuthService"; }
    
    /**
     * @brief 验证用户凭据
     * @param username 用户名
     * @param password 密码
     * @return 验证结果
     */
    struct AuthResult {
        bool success;
        std::string message;
        std::string token;  // 成功时返回token
    };
    
    AuthResult authenticateUser(const std::string& username, const std::string& password);
    
private:
    /**
     * @brief 生成认证token
     */
    std::string generateToken(const std::string& username);
    
    /**
     * @brief 模拟数据库查询延迟
     */
    void simulateDatabaseQuery() {
        simulateBusinessDelay(50); // 模拟50ms数据库查询
    }
};

/**
 * @brief 业务服务工厂
 */
class BusinessServiceFactory {
public:
    static std::unique_ptr<UserAuthService> createUserAuthService() {
        return std::make_unique<UserAuthService>();
    }
    
    // 可以添加更多服务创建方法
    // static std::unique_ptr<OrderService> createOrderService();
    // static std::unique_ptr<PaymentService> createPaymentService();
};
