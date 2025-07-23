#include "TraceContext.h"
#include <random>
#include <chrono>
#include <thread>
#include <sstream>
#include <iomanip>

namespace base {

// ============================================================================
// TraceIdGenerator Implementation
// ============================================================================

// 线程本地存储的随机数生成器
thread_local std::mt19937 TraceIdGenerator::rng_;
thread_local bool TraceIdGenerator::rngInitialized_ = false;

void TraceIdGenerator::initializeRng() {
    if (!rngInitialized_) {
        // 使用当前时间和线程ID作为种子
        auto now = std::chrono::high_resolution_clock::now();
        auto nanos = std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch()).count();
        auto threadId = std::hash<std::thread::id>{}(std::this_thread::get_id());
        
        rng_.seed(static_cast<std::mt19937::result_type>(nanos ^ threadId));
        rngInitialized_ = true;
    }
}

std::string TraceIdGenerator::generateTraceId() {
    initializeRng();
    
    std::ostringstream oss;
    oss << getTimestampString() << "-" 
        << getThreadIdString() << "-" 
        << getRandomHex(8);
    
    return oss.str();
}

bool TraceIdGenerator::isValidTraceId(const std::string& traceId) {
    // 简单的格式验证：检查是否包含两个'-'分隔符
    size_t firstDash = traceId.find('-');
    if (firstDash == std::string::npos) return false;
    
    size_t secondDash = traceId.find('-', firstDash + 1);
    if (secondDash == std::string::npos) return false;
    
    // 检查长度是否合理 (大约30-40字符)
    return traceId.length() >= 20 && traceId.length() <= 50;
}

std::string TraceIdGenerator::getTimestampString() {
    auto now = std::chrono::system_clock::now();
    auto time_t = std::chrono::system_clock::to_time_t(now);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()) % 1000;
    
    std::ostringstream oss;
    oss << std::put_time(std::localtime(&time_t), "%Y%m%d%H%M%S")
        << std::setfill('0') << std::setw(3) << ms.count();
    
    return oss.str();
}

std::string TraceIdGenerator::getThreadIdString() {
    auto threadId = std::hash<std::thread::id>{}(std::this_thread::get_id());
    
    std::ostringstream oss;
    oss << std::hex << (threadId & 0xFFFFFF); // 取低24位
    
    return oss.str();
}

std::string TraceIdGenerator::getRandomHex(size_t length) {
    std::uniform_int_distribution<> dis(0, 15);
    std::ostringstream oss;
    
    for (size_t i = 0; i < length; ++i) {
        oss << std::hex << dis(rng_);
    }
    
    return oss.str();
}

// ============================================================================
// TraceContext Implementation
// ============================================================================

thread_local std::string TraceContext::currentTraceId_;

void TraceContext::setTraceId(const std::string& traceId) {
    currentTraceId_ = traceId;
}

std::string TraceContext::getTraceId() {
    return currentTraceId_;
}

void TraceContext::clearTraceId() {
    currentTraceId_.clear();
}

bool TraceContext::hasTraceId() {
    return !currentTraceId_.empty();
}

// ============================================================================
// TraceGuard Implementation
// ============================================================================

TraceGuard::TraceGuard(const std::string& traceId) 
    : traceId_(traceId), previousTraceId_(TraceContext::getTraceId()) {
    TraceContext::setTraceId(traceId_);
}

TraceGuard::~TraceGuard() {
    TraceContext::setTraceId(previousTraceId_);
}

} // namespace base
