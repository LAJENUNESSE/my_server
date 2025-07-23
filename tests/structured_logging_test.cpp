#include <gtest/gtest.h>
#include "base/TraceContext.h"
#include "base/StructuredLogger.h"
#include <thread>
#include <chrono>

using namespace base;

class TraceContextTest : public ::testing::Test {
protected:
    void TearDown() override {
        // 清理trace context
        TraceContext::clearTraceId();
    }
};

TEST_F(TraceContextTest, CanGenerateValidTraceId) {
    std::string traceId = TraceIdGenerator::generateTraceId();
    
    // 验证trace ID不为空
    EXPECT_FALSE(traceId.empty());
    
    // 验证格式正确
    EXPECT_TRUE(TraceIdGenerator::isValidTraceId(traceId));
    
    // 验证包含分隔符
    EXPECT_NE(traceId.find('-'), std::string::npos);
    
    std::cout << "Generated trace ID: " << traceId << std::endl;
}

TEST_F(TraceContextTest, GeneratedTraceIdsAreUnique) {
    std::string traceId1 = TraceIdGenerator::generateTraceId();
    std::string traceId2 = TraceIdGenerator::generateTraceId();
    
    EXPECT_NE(traceId1, traceId2);
}

TEST_F(TraceContextTest, CanSetAndGetTraceId) {
    std::string testTraceId = "test-trace-12345";
    
    // 初始状态应该没有trace ID
    EXPECT_FALSE(TraceContext::hasTraceId());
    EXPECT_TRUE(TraceContext::getTraceId().empty());
    
    // 设置trace ID
    TraceContext::setTraceId(testTraceId);
    
    // 验证可以获取
    EXPECT_TRUE(TraceContext::hasTraceId());
    EXPECT_EQ(TraceContext::getTraceId(), testTraceId);
    
    // 清除trace ID
    TraceContext::clearTraceId();
    
    // 验证已清除
    EXPECT_FALSE(TraceContext::hasTraceId());
    EXPECT_TRUE(TraceContext::getTraceId().empty());
}

TEST_F(TraceContextTest, TraceContextIsThreadLocal) {
    std::string mainTraceId = "main-thread-trace";
    std::string otherTraceId = "other-thread-trace";
    
    // 在主线程设置trace ID
    TraceContext::setTraceId(mainTraceId);
    EXPECT_EQ(TraceContext::getTraceId(), mainTraceId);
    
    // 在另一个线程中设置不同的trace ID
    std::thread otherThread([&otherTraceId, &mainTraceId]() {
        // 新线程应该没有trace ID
        EXPECT_FALSE(TraceContext::hasTraceId());
        
        // 设置不同的trace ID
        TraceContext::setTraceId(otherTraceId);
        EXPECT_EQ(TraceContext::getTraceId(), otherTraceId);
        
        // 主线程的trace ID不应该被影响
        // 注意：这里不能直接验证主线程的trace ID，因为那是另一个线程的context
    });
    
    otherThread.join();
    
    // 主线程的trace ID应该没有改变
    EXPECT_EQ(TraceContext::getTraceId(), mainTraceId);
}

TEST_F(TraceContextTest, TraceGuardWorksCorrectly) {
    std::string originalTraceId = "original-trace";
    std::string guardTraceId = "guard-trace";
    
    // 设置原始trace ID
    TraceContext::setTraceId(originalTraceId);
    EXPECT_EQ(TraceContext::getTraceId(), originalTraceId);
    
    {
        // 创建guard，设置新的trace ID
        TraceGuard guard(guardTraceId);
        EXPECT_EQ(TraceContext::getTraceId(), guardTraceId);
        EXPECT_EQ(guard.getTraceId(), guardTraceId);
    } // guard析构
    
    // guard析构后应该恢复原始trace ID
    EXPECT_EQ(TraceContext::getTraceId(), originalTraceId);
}

TEST_F(TraceContextTest, NestedTraceGuardsWork) {
    std::string trace1 = "trace-1";
    std::string trace2 = "trace-2";
    std::string trace3 = "trace-3";
    
    TraceContext::setTraceId(trace1);
    EXPECT_EQ(TraceContext::getTraceId(), trace1);
    
    {
        TraceGuard guard1(trace2);
        EXPECT_EQ(TraceContext::getTraceId(), trace2);
        
        {
            TraceGuard guard2(trace3);
            EXPECT_EQ(TraceContext::getTraceId(), trace3);
        }
        
        // 回到trace2
        EXPECT_EQ(TraceContext::getTraceId(), trace2);
    }
    
    // 回到trace1
    EXPECT_EQ(TraceContext::getTraceId(), trace1);
}

class StructuredLoggerTest : public ::testing::Test {
protected:
    void SetUp() override {
        // 重新初始化日志系统以确保测试的独立性
        StructuredLogger::initialize(spdlog::level::debug, true, false);
    }
    
    void TearDown() override {
        TraceContext::clearTraceId();
    }
};

TEST_F(StructuredLoggerTest, CanInitializeLogger) {
    auto logger = StructuredLogger::getLogger();
    EXPECT_NE(logger, nullptr);
}

TEST_F(StructuredLoggerTest, CanLogWithFields) {
    // 这个测试主要验证不会崩溃，具体的日志输出需要手动验证
    nlohmann::json fields = {
        {"test_field", "test_value"},
        {"number_field", 42}
    };
    
    EXPECT_NO_THROW({
        StructuredLogger::logWithFields(spdlog::level::info, "Test message", fields);
    });
}

TEST_F(StructuredLoggerTest, CanLogHttpRequest) {
    EXPECT_NO_THROW({
        StructuredLogger::logHttpRequest("GET", "/test", 200, 15.5, "127.0.0.1");
    });
}

TEST_F(StructuredLoggerTest, CanLogError) {
    nlohmann::json context = {
        {"error_code", 500},
        {"user_id", "test_user"}
    };
    
    EXPECT_NO_THROW({
        StructuredLogger::logError("Test error message", "TestComponent", context);
    });
}

TEST_F(StructuredLoggerTest, CanLogPerformance) {
    nlohmann::json metrics = {
        {"cpu_usage", 75.5},
        {"memory_mb", 512}
    };
    
    EXPECT_NO_THROW({
        StructuredLogger::logPerformance("database_query", 123.45, metrics);
    });
}

TEST_F(StructuredLoggerTest, LogsIncludeTraceIdWhenSet) {
    std::string testTraceId = TraceIdGenerator::generateTraceId();
    TraceGuard guard(testTraceId);
    
    // 这个测试验证在有trace ID的情况下不会崩溃
    // 实际的trace ID包含需要通过查看日志输出来验证
    EXPECT_NO_THROW({
        StructuredLogger::logWithFields(spdlog::level::info, "Test message with trace ID", {
            {"test", "value"}
        });
    });
    
    // 验证trace ID确实被设置了
    EXPECT_EQ(TraceContext::getTraceId(), testTraceId);
}
