#pragma once

#include <string>
#include <random>
#include <sstream>
#include <iomanip>
#include <chrono>
#include <thread>

namespace base {

/**
 * @brief 追踪ID生成器
 * 
 * 用于生成全局唯一的追踪ID，用于跟踪单个HTTP请求的完整生命周期
 */
class TraceIdGenerator {
public:
    /**
     * @brief 生成新的追踪ID
     * @return 全局唯一的追踪ID字符串
     * 
     * 格式：{timestamp}-{thread_id}-{random_hex}
     * 示例：20250723105530123-7f8a9b-a1b2c3d4
     */
    static std::string generateTraceId();

    /**
     * @brief 验证追踪ID格式是否正确
     * @param traceId 要验证的追踪ID
     * @return true 如果格式正确
     */
    static bool isValidTraceId(const std::string& traceId);

private:
    static thread_local std::mt19937 rng_;
    static thread_local bool rngInitialized_;
    
    static void initializeRng();
    static std::string getTimestampString();
    static std::string getThreadIdString();
    static std::string getRandomHex(size_t length);
};

/**
 * @brief 追踪上下文管理器
 * 
 * 管理当前线程的追踪ID，支持线程本地存储
 */
class TraceContext {
public:
    /**
     * @brief 设置当前线程的追踪ID
     * @param traceId 追踪ID
     */
    static void setTraceId(const std::string& traceId);

    /**
     * @brief 获取当前线程的追踪ID
     * @return 当前线程的追踪ID，如果未设置则返回空字符串
     */
    static std::string getTraceId();

    /**
     * @brief 清除当前线程的追踪ID
     */
    static void clearTraceId();

    /**
     * @brief 检查当前线程是否有追踪ID
     * @return true 如果当前线程有追踪ID
     */
    static bool hasTraceId();

private:
    static thread_local std::string currentTraceId_;
};

/**
 * @brief RAII风格的追踪上下文守卫
 * 
 * 在构造时设置追踪ID，在析构时自动清除
 */
class TraceGuard {
public:
    explicit TraceGuard(const std::string& traceId);
    ~TraceGuard();

    // 禁止拷贝和移动
    TraceGuard(const TraceGuard&) = delete;
    TraceGuard& operator=(const TraceGuard&) = delete;
    TraceGuard(TraceGuard&&) = delete;
    TraceGuard& operator=(TraceGuard&&) = delete;

    /**
     * @brief 获取当前守卫的追踪ID
     * @return 追踪ID
     */
    const std::string& getTraceId() const { return traceId_; }

private:
    std::string traceId_;
    std::string previousTraceId_;
};

} // namespace base
