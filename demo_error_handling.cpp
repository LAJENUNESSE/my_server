#include "base/ErrorHandler.h"
#include "net/Socket.h"
#include "net/InetAddress.h"
#include <iostream>
#include <thread>
#include <chrono>

using namespace ErrorHandling;

void demonstrateErrorHandling() {
    std::cout << "=== 错误处理系统演示 ===" << std::endl;
    
    // 1. 演示系统调用错误处理
    std::cout << "\n1. 系统调用错误处理演示:" << std::endl;
    
    // 演示不同级别的错误日志
    SystemCallErrorHandler::handleError("demo_operation", EAGAIN, ErrorLevel::INFO, "这是一个信息级别的错误");
    SystemCallErrorHandler::handleError("demo_operation", EINTR, ErrorLevel::WARNING, "这是一个警告级别的错误");
    SystemCallErrorHandler::handleError("demo_operation", EBADF, ErrorLevel::ERROR, "这是一个错误级别的错误");
    SystemCallErrorHandler::handleError("demo_operation", EINVAL, ErrorLevel::CRITICAL, "这是一个关键级别的错误");
    
    // 2. 演示重试机制
    std::cout << "\n2. 重试机制演示:" << std::endl;
    
    int attempt_count = 0;
    auto simulatedOperation = [&attempt_count]() -> int {
        attempt_count++;
        std::cout << "   尝试 #" << attempt_count << std::endl;
        
        if (attempt_count <= 2) {
            errno = EAGAIN; // 模拟临时失败
            return -1;
        }
        return 42; // 成功
    };
    
    int result = SystemCallErrorHandler::executeWithRetry(simulatedOperation, "模拟网络连接", 3, 100);
    std::cout << "   操作结果: " << (result == 42 ? "成功" : "失败") << std::endl;
    
    // 3. 演示网络错误处理
    std::cout << "\n3. 网络错误处理演示:" << std::endl;
    
    // accept错误处理
    std::cout << "   accept错误处理:" << std::endl;
    bool recoverable1 = NetworkErrorHandler::handleAcceptError(EAGAIN, "accept演示");
    bool recoverable2 = NetworkErrorHandler::handleAcceptError(EBADF, "accept演示");
    std::cout << "   EAGAIN可恢复: " << (recoverable1 ? "是" : "否") << std::endl;
    std::cout << "   EBADF可恢复: " << (recoverable2 ? "是" : "否") << std::endl;
    
    // socket错误处理
    std::cout << "   socket错误处理:" << std::endl;
    NetworkErrorHandler::handleSocketError(EACCES, "socket演示");
    
    // 4. 演示资源错误处理
    std::cout << "\n4. 资源错误处理演示:" << std::endl;
    
    ResourceErrorHandler::handleFileDescriptorExhaustion("文件描述符耗尽演示");
    ResourceErrorHandler::handleMemoryExhaustion("内存耗尽演示");
    
    // 5. 演示错误描述功能
    std::cout << "\n5. 错误描述功能演示:" << std::endl;
    
    std::cout << "   EACCES: " << SystemCallErrorHandler::getErrorDescription(EACCES) << std::endl;
    std::cout << "   EADDRINUSE: " << SystemCallErrorHandler::getErrorDescription(EADDRINUSE) << std::endl;
    std::cout << "   EAGAIN: " << SystemCallErrorHandler::getErrorDescription(EAGAIN) << std::endl;
    std::cout << "   EMFILE: " << SystemCallErrorHandler::getErrorDescription(EMFILE) << std::endl;
    
    // 6. 演示可恢复错误判断
    std::cout << "\n6. 可恢复错误判断演示:" << std::endl;
    
    int errorCodes[] = {EAGAIN, EINTR, ECONNABORTED, EACCES, EBADF, EINVAL};
    const char* errorNames[] = {"EAGAIN", "EINTR", "ECONNABORTED", "EACCES", "EBADF", "EINVAL"};
    
    for (int i = 0; i < 6; i++) {
        bool recoverable = SystemCallErrorHandler::isRecoverableError(errorCodes[i]);
        std::cout << "   " << errorNames[i] << "可恢复: " << (recoverable ? "是" : "否") << std::endl;
    }
    
    std::cout << "\n=== 演示完成 ===" << std::endl;
}

int main() {
    std::cout << "错误处理系统演示程序" << std::endl;
    std::cout << "作者: C++服务器项目团队" << std::endl;
    std::cout << "版本: 1.0.0" << std::endl;
    
    try {
        demonstrateErrorHandling();
    } catch (const std::exception& e) {
        std::cerr << "演示过程中发生异常: " << e.what() << std::endl;
        return 1;
    }
    
    return 0;
}
