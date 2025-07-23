#include <gtest/gtest.h>
#include "base/ServiceContainer.h"
#include "base/UserAuthService.h"
#include "base/ApplicationService.h"
#include "base/MetricsService.h"
#include "nlohmann/json.hpp"
#include <memory>

using namespace base;

// 测试用的简单服务接口
class ITestService {
public:
    virtual ~ITestService() = default;
    virtual std::string getMessage() const = 0;
};

class TestServiceImpl : public ITestService {
public:
    std::string getMessage() const override {
        return "Test service message";
    }
};

class ServiceContainerTest : public ::testing::Test {
protected:
    void SetUp() override {
        container_ = std::make_shared<ServiceContainer>();
    }

    std::shared_ptr<ServiceContainer> container_;
};

TEST_F(ServiceContainerTest, CanRegisterAndRetrieveSingletonService) {
    // 注册单例服务
    auto testService = std::make_shared<TestServiceImpl>();
    container_->registerSingleton<ITestService>(testService);

    // 验证可以检测到服务
    EXPECT_TRUE(container_->hasService<ITestService>());

    // 获取服务
    auto retrievedService = container_->getService<ITestService>();
    ASSERT_NE(retrievedService, nullptr);
    EXPECT_EQ(retrievedService->getMessage(), "Test service message");

    // 验证单例特性：多次获取应该返回同一个实例
    auto secondRetrieval = container_->getService<ITestService>();
    EXPECT_EQ(retrievedService.get(), secondRetrieval.get());
}

TEST_F(ServiceContainerTest, CanRegisterAndRetrieveFactoryService) {
    // 注册工厂服务
    container_->registerFactory<ITestService>([]() {
        return std::make_shared<TestServiceImpl>();
    });

    // 验证可以检测到服务
    EXPECT_TRUE(container_->hasService<ITestService>());

    // 获取服务
    auto service = container_->getService<ITestService>();
    ASSERT_NE(service, nullptr);
    EXPECT_EQ(service->getMessage(), "Test service message");
}

TEST_F(ServiceContainerTest, ThrowsExceptionForUnregisteredService) {
    // 尝试获取未注册的服务应该抛出异常
    EXPECT_FALSE(container_->hasService<ITestService>());
    EXPECT_THROW(container_->getService<ITestService>(), std::runtime_error);
}

TEST_F(ServiceContainerTest, CanClearAllServices) {
    // 注册一些服务
    auto testService = std::make_shared<TestServiceImpl>();
    container_->registerSingleton<ITestService>(testService);

    EXPECT_TRUE(container_->hasService<ITestService>());

    // 清空所有服务
    container_->clear();

    // 验证服务已被清空
    EXPECT_FALSE(container_->hasService<ITestService>());
    EXPECT_THROW(container_->getService<ITestService>(), std::runtime_error);
}

class UserAuthServiceTest : public ::testing::Test {
protected:
    void SetUp() override {
        authService_ = std::make_shared<SimpleUserAuthService>();
    }

    std::shared_ptr<IUserAuthService> authService_;
};

TEST_F(UserAuthServiceTest, AuthenticateValidCredentials) {
    EXPECT_TRUE(authService_->authenticate("admin", "123456"));
}

TEST_F(UserAuthServiceTest, AuthenticateInvalidCredentials) {
    EXPECT_FALSE(authService_->authenticate("admin", "wrongpassword"));
    EXPECT_FALSE(authService_->authenticate("wronguser", "123456"));
    EXPECT_FALSE(authService_->authenticate("", ""));
}

TEST_F(UserAuthServiceTest, GetUserInfoForValidUser) {
    std::string userInfo = authService_->getUserInfo("admin");
    EXPECT_FALSE(userInfo.empty());
    
    // 验证返回的是有效的JSON格式
    EXPECT_NO_THROW({
        auto json = nlohmann::json::parse(userInfo);
        EXPECT_EQ(json["username"], "admin");
        EXPECT_EQ(json["role"], "administrator");
    });
}

TEST_F(UserAuthServiceTest, GetUserInfoForInvalidUser) {
    std::string userInfo = authService_->getUserInfo("nonexistentuser");
    EXPECT_TRUE(userInfo.empty());
}

class ApplicationServiceIntegrationTest : public ::testing::Test {
protected:
    void SetUp() override {
        container_ = std::make_shared<ServiceContainer>();
        
        // 设置所有依赖
        auto metricsService = std::make_shared<base::MetricsService>();
        container_->registerSingleton<base::MetricsService>(metricsService);
        
        auto userAuthService = std::make_shared<SimpleUserAuthService>();
        container_->registerSingleton<IUserAuthService>(userAuthService);
        
        appService_ = std::make_shared<ApplicationService>(container_);
    }

    std::shared_ptr<ServiceContainer> container_;
    std::shared_ptr<ApplicationService> appService_;
};

TEST_F(ApplicationServiceIntegrationTest, CanInitializeWithDependencies) {
    // ApplicationService应该能够成功初始化并获取所需依赖
    EXPECT_NE(appService_, nullptr);
}

// 注意：为了完整测试ApplicationService的HTTP处理方法，
// 我们需要创建HttpRequest和HttpResponse的mock对象
// 这里暂时跳过这些测试，因为它们需要更复杂的设置
