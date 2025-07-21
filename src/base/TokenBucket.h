#pragma once

#include <chrono>
#include <algorithm> // for std::min

// 令牌桶算法实现的速率限制器
class TokenBucket
{
public:
    // capacity: 桶的容量；rate: 每秒放入的令牌数
    TokenBucket(double capacity, double rate)
        : capacity_(capacity),
          tokens_(capacity),
          rate_(rate),
          last_timestamp_(std::chrono::steady_clock::now()) {}

    // 尝试消耗一个令牌，成功返回 true，失败返回 false
    bool consume()
    {
        refill();
        if (tokens_ >= 1.0)
        {
            tokens_ -= 1.0;
            return true;
        }
        return false;
    }

private:
    // 根据时间差，补充令牌
    void refill()
    {
        auto now = std::chrono::steady_clock::now();
        // 计算时间差（秒）
        std::chrono::duration<double> elapsed = now - last_timestamp_;
        // 计算这段时间应该生成的令牌数
        double new_tokens = elapsed.count() * rate_;
        if (new_tokens > 0)
        {
            // 令牌数不能超过容量
            tokens_ = std::min(capacity_, tokens_ + new_tokens);
            last_timestamp_ = now;
        }
    }

    const double capacity_;                                // 桶的容量
    double tokens_;                                        // 当前桶中的令牌数
    const double rate_;                                    // 令牌放入速率 (个/秒)
    std::chrono::steady_clock::time_point last_timestamp_; // 上次放令牌的时间
};