#pragma once

#include <memory>
#include <vector>
#include <stack>
#include <mutex>
#include <atomic>
#include <cstddef>

/**
 * @brief 高性能内存池实现
 * 
 * 减少动态内存分配，提升性能和减少内存碎片
 */
class MemoryPool {
public:
    /**
     * @brief 构造函数
     * @param blockSize 每个内存块的大小
     * @param initialBlocks 初始预分配的块数量
     * @param maxBlocks 最大块数量限制
     */
    MemoryPool(size_t blockSize, size_t initialBlocks = 100, size_t maxBlocks = 10000);
    
    ~MemoryPool();

    /**
     * @brief 分配内存块
     * @return 内存块指针，失败返回nullptr
     */
    void* allocate();

    /**
     * @brief 释放内存块
     * @param ptr 要释放的内存块指针
     */
    void deallocate(void* ptr);

    /**
     * @brief 获取统计信息
     */
    struct Stats {
        size_t totalAllocated;
        size_t totalDeallocated;
        size_t currentInUse;
        size_t peakUsage;
        size_t totalBlocks;
        size_t availableBlocks;
    };
    
    Stats getStats() const;

    /**
     * @brief 预分配更多内存块
     * @param count 要分配的块数量
     */
    bool preallocate(size_t count);

private:
    const size_t blockSize_;
    const size_t maxBlocks_;
    
    std::vector<void*> allBlocks_;  // 所有分配的大块内存
    std::stack<void*> freeBlocks_;  // 可用的内存块
    
    mutable std::mutex mutex_;
    
    // 统计信息
    std::atomic<size_t> totalAllocated_{0};
    std::atomic<size_t> totalDeallocated_{0};
    std::atomic<size_t> currentInUse_{0};
    std::atomic<size_t> peakUsage_{0};
    
    /**
     * @brief 分配新的内存块批次
     * @param count 要分配的块数量
     */
    bool allocateNewBatch(size_t count);
};

/**
 * @brief 全局内存池管理器
 */
class GlobalMemoryPools {
public:
    static GlobalMemoryPools& getInstance();
    
    /**
     * @brief 获取指定大小的内存池
     */
    MemoryPool* getPool(size_t size);
    
    /**
     * @brief 预定义的内存池大小
     */
    enum PoolSizes {
        SMALL_BUFFER = 1024,      // 1KB - HTTP头部等
        MEDIUM_BUFFER = 8192,     // 8KB - HTTP响应体等
        LARGE_BUFFER = 65536,     // 64KB - 大文件传输等
        HTTP_REQUEST = 4096,      // 4KB - HTTP请求对象
        TCP_CONNECTION = 512      // 512B - 连接对象相关
    };

private:
    GlobalMemoryPools();
    ~GlobalMemoryPools();
    
    std::unique_ptr<MemoryPool> smallPool_;
    std::unique_ptr<MemoryPool> mediumPool_;
    std::unique_ptr<MemoryPool> largePool_;
    std::unique_ptr<MemoryPool> httpRequestPool_;
    std::unique_ptr<MemoryPool> tcpConnectionPool_;
};

/**
 * @brief RAII内存管理器
 */
template<typename T>
class PooledObject {
public:
    PooledObject(MemoryPool* pool) : pool_(pool) {
        ptr_ = static_cast<T*>(pool_->allocate());
        if (ptr_) {
            new(ptr_) T();  // 就地构造
        }
    }
    
    template<typename... Args>
    PooledObject(MemoryPool* pool, Args&&... args) : pool_(pool) {
        ptr_ = static_cast<T*>(pool_->allocate());
        if (ptr_) {
            new(ptr_) T(std::forward<Args>(args)...);  // 就地构造
        }
    }
    
    ~PooledObject() {
        if (ptr_) {
            ptr_->~T();  // 显式析构
            pool_->deallocate(ptr_);
        }
    }
    
    T* get() { return ptr_; }
    const T* get() const { return ptr_; }
    
    T& operator*() { 
        if (!ptr_) {
            throw std::runtime_error("Attempting to dereference null PooledObject");
        }
        return *ptr_; 
    }
    const T& operator*() const { 
        if (!ptr_) {
            throw std::runtime_error("Attempting to dereference null PooledObject");
        }
        return *ptr_; 
    }
    
    T* operator->() { 
        if (!ptr_) {
            throw std::runtime_error("Attempting to access null PooledObject");
        }
        return ptr_; 
    }
    const T* operator->() const { 
        if (!ptr_) {
            throw std::runtime_error("Attempting to access null PooledObject");
        }
        return ptr_; 
    }
    
    explicit operator bool() const { return ptr_ != nullptr; }

private:
    MemoryPool* pool_;
    T* ptr_;
};
