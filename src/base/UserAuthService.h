#pragma once

#include <string>
#include <memory>

namespace base {

/**
 * @brief 用户认证服务接口
 * 
 * 定义用户认证相关的业务逻辑接口
 */
class IUserAuthService {
public:
    virtual ~IUserAuthService() = default;

    /**
     * @brief 验证用户凭证
     * @param username 用户名
     * @param password 密码
     * @return true 如果认证成功
     */
    virtual bool authenticate(const std::string& username, const std::string& password) = 0;

    /**
     * @brief 获取用户信息
     * @param username 用户名
     * @return 用户信息的JSON字符串，如果用户不存在则返回空字符串
     */
    virtual std::string getUserInfo(const std::string& username) = 0;
};

/**
 * @brief 简单的用户认证服务实现
 * 
 * 这是一个演示实现，实际项目中可能需要连接数据库或其他认证系统
 */
class SimpleUserAuthService : public IUserAuthService {
public:
    SimpleUserAuthService() = default;
    ~SimpleUserAuthService() override = default;

    bool authenticate(const std::string& username, const std::string& password) override;
    std::string getUserInfo(const std::string& username) override;

private:
    // 这里可以添加缓存、数据库连接等成员变量
};

} // namespace base
