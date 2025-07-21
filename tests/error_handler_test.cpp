#include "gtest/gtest.h"
#include "base/ErrorHandler.h"
#include <errno.h>
#include <sstream>
#include <iostream>

using namespace ErrorHandling;

class ErrorHandlerTest : public ::testing::Test {
protected:
    void SetUp() override {
        // 重定向标准输出以捕获日志
        old_cout_buffer = std::cout.rdbuf();
        std::cout.rdbuf(captured_output.rdbuf());
    }
    
    void TearDown() override {
        // 恢复标准输出
        std::cout.rdbuf(old_cout_buffer);
    }
    
    std::string getCapturedOutput() {
        return captured_output.str();
    }
    
    void clearCapturedOutput() {
        captured_output.str("");
        captured_output.clear();
    }

private:
    std::stringstream captured_output;
    std::streambuf* old_cout_buffer;
};

// 测试错误描述获取
TEST_F(ErrorHandlerTest, GetErrorDescription) {
    EXPECT_EQ(SystemCallErrorHandler::getErrorDescription(EACCES), "Permission denied");
    EXPECT_EQ(SystemCallErrorHandler::getErrorDescription(EADDRINUSE), "Address already in use");
    EXPECT_EQ(SystemCallErrorHandler::getErrorDescription(EAGAIN), "Resource temporarily unavailable (would block)");
    EXPECT_EQ(SystemCallErrorHandler::getErrorDescription(EMFILE), "Too many open files (per process limit)");
    EXPECT_EQ(SystemCallErrorHandler::getErrorDescription(ENFILE), "Too many open files (system limit)");
}

// 测试可恢复错误判断
TEST_F(ErrorHandlerTest, IsRecoverableError) {
    // 可恢复的错误
    EXPECT_TRUE(SystemCallErrorHandler::isRecoverableError(EAGAIN));
    EXPECT_TRUE(SystemCallErrorHandler::isRecoverableError(EWOULDBLOCK));
    EXPECT_TRUE(SystemCallErrorHandler::isRecoverableError(EINTR));
    EXPECT_TRUE(SystemCallErrorHandler::isRecoverableError(ECONNABORTED));
    EXPECT_TRUE(SystemCallErrorHandler::isRecoverableError(EMFILE));
    EXPECT_TRUE(SystemCallErrorHandler::isRecoverableError(ENFILE));
    
    // 不可恢复的错误
    EXPECT_FALSE(SystemCallErrorHandler::isRecoverableError(EACCES));
    EXPECT_FALSE(SystemCallErrorHandler::isRecoverableError(EADDRINUSE));
    EXPECT_FALSE(SystemCallErrorHandler::isRecoverableError(EBADF));
    EXPECT_FALSE(SystemCallErrorHandler::isRecoverableError(EINVAL));
}

// 测试错误处理
TEST_F(ErrorHandlerTest, HandleError) {
    clearCapturedOutput();
    
    // 测试INFO级别错误
    bool result = SystemCallErrorHandler::handleError("test_syscall", EAGAIN, ErrorLevel::INFO, "test context");
    EXPECT_TRUE(result);
    
    std::string output = getCapturedOutput();
    EXPECT_TRUE(output.find("[INFO]") != std::string::npos);
    EXPECT_TRUE(output.find("test_syscall") != std::string::npos);
    EXPECT_TRUE(output.find("Resource temporarily unavailable") != std::string::npos);
    EXPECT_TRUE(output.find("test context") != std::string::npos);
    
    clearCapturedOutput();
    
    // 测试CRITICAL级别错误
    result = SystemCallErrorHandler::handleError("critical_syscall", EBADF, ErrorLevel::CRITICAL);
    EXPECT_FALSE(result);
    
    output = getCapturedOutput();
    EXPECT_TRUE(output.find("[CRITICAL]") != std::string::npos);
    EXPECT_TRUE(output.find("critical_syscall") != std::string::npos);
}

// 测试重试机制
TEST_F(ErrorHandlerTest, ExecuteWithRetry) {
    clearCapturedOutput();
    
    int attempt_count = 0;
    
    // 模拟一个会失败两次然后成功的操作
    auto operation = [&attempt_count]() -> int {
        attempt_count++;
        if (attempt_count <= 2) {
            errno = EAGAIN; // 可恢复错误
            return -1;
        }
        return 42; // 成功
    };
    
    int result = SystemCallErrorHandler::executeWithRetry(operation, "test_operation", 3, 10);
    EXPECT_EQ(result, 42);
    EXPECT_EQ(attempt_count, 3);
    
    std::string output = getCapturedOutput();
    EXPECT_TRUE(output.find("test_operation succeeded after 2 retries") != std::string::npos);
}

// 测试重试失败情况
TEST_F(ErrorHandlerTest, ExecuteWithRetryFails) {
    clearCapturedOutput();
    
    int attempt_count = 0;
    
    // 模拟一个总是失败的操作
    auto operation = [&attempt_count]() -> int {
        attempt_count++;
        errno = EAGAIN; // 可恢复错误
        return -1;
    };
    
    int result = SystemCallErrorHandler::executeWithRetry(operation, "failing_operation", 2, 10);
    EXPECT_EQ(result, -1);
    EXPECT_EQ(attempt_count, 3); // 原始尝试 + 2次重试
    
    std::string output = getCapturedOutput();
    EXPECT_TRUE(output.find("failing_operation failed") != std::string::npos);
    EXPECT_TRUE(output.find("Failed after 2 retries") != std::string::npos);
}

// 测试不可恢复错误不进行重试
TEST_F(ErrorHandlerTest, NonRecoverableErrorNoRetry) {
    clearCapturedOutput();
    
    int attempt_count = 0;
    
    auto operation = [&attempt_count]() -> int {
        attempt_count++;
        errno = EBADF; // 不可恢复错误
        return -1;
    };
    
    int result = SystemCallErrorHandler::executeWithRetry(operation, "non_recoverable_operation", 3, 10);
    EXPECT_EQ(result, -1);
    EXPECT_EQ(attempt_count, 1); // 只尝试一次
    
    std::string output = getCapturedOutput();
    EXPECT_TRUE(output.find("non_recoverable_operation failed") != std::string::npos);
}

// 测试网络错误处理
TEST_F(ErrorHandlerTest, NetworkErrorHandling) {
    clearCapturedOutput();
    
    // 测试accept错误处理
    EXPECT_TRUE(NetworkErrorHandler::handleAcceptError(EAGAIN, "accept test"));
    EXPECT_TRUE(NetworkErrorHandler::handleAcceptError(EINTR, "interrupt test"));
    EXPECT_TRUE(NetworkErrorHandler::handleAcceptError(ECONNABORTED, "connection aborted"));
    EXPECT_TRUE(NetworkErrorHandler::handleAcceptError(EMFILE, "fd exhaustion"));
    EXPECT_FALSE(NetworkErrorHandler::handleAcceptError(EBADF, "bad fd"));
    
    // 测试socket错误处理
    EXPECT_FALSE(NetworkErrorHandler::handleSocketError(EACCES, "socket test"));
    
    // 测试bind错误处理
    EXPECT_FALSE(NetworkErrorHandler::handleBindError(EADDRINUSE, "bind test"));
    
    // 测试listen错误处理
    EXPECT_FALSE(NetworkErrorHandler::handleListenError(EBADF, "listen test"));
    
    std::string output = getCapturedOutput();
    EXPECT_TRUE(output.find("accept") != std::string::npos);
    EXPECT_TRUE(output.find("socket") != std::string::npos);
    EXPECT_TRUE(output.find("bind") != std::string::npos);
    EXPECT_TRUE(output.find("listen") != std::string::npos);
}

// 测试资源错误处理
TEST_F(ErrorHandlerTest, ResourceErrorHandling) {
    clearCapturedOutput();
    
    EXPECT_TRUE(ResourceErrorHandler::handleFileDescriptorExhaustion("fd test"));
    EXPECT_TRUE(ResourceErrorHandler::handleMemoryExhaustion("memory test"));
    
    std::string output = getCapturedOutput();
    EXPECT_TRUE(output.find("File descriptor exhaustion") != std::string::npos);
    EXPECT_TRUE(output.find("Memory exhaustion") != std::string::npos);
    EXPECT_TRUE(output.find("fd test") != std::string::npos);
    EXPECT_TRUE(output.find("memory test") != std::string::npos);
}
