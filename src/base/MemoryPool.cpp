#include "MemoryPool.h"
#include <spdlog/spdlog.h>
#include <cstdlib>
#include <algorithm>

MemoryPool::MemoryPool(size_t blockSize, size_t initialBlocks, size_t maxBlocks)
    : blockSize_(blockSize), maxBlocks_(maxBlocks) {
    
    // 修复除零风险：验证 blockSize > 0
    if (blockSize_ == 0) {
        throw std::invalid_argument("blockSize must be greater than 0");
    }
    
    // 修复无效配置：验证 blockSize 不超过 chunk 大小
    if (blockSize_ > 8192) {
        throw std::invalid_argument("blockSize must not exceed 8192 bytes");
    }
    
    spdlog::debug("Creating memory pool: blockSize={}, initialBlocks={}, maxBlocks={}", 
                  blockSize_, initialBlocks, maxBlocks_);
    
    // 预分配初始内存块
    preallocate(initialBlocks);
}

MemoryPool::~MemoryPool() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    // 释放所有分配的大块内存
    for (void* block : allBlocks_) {
        std::free(block);
    }
    
    spdlog::debug("Memory pool destroyed: totalAllocated={}, totalDeallocated={}, leaked={}", 
                  totalAllocated_.load(), totalDeallocated_.load(), 
                  totalAllocated_.load() - totalDeallocated_.load());
}

void* MemoryPool::allocate() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    // 如果没有可用块，尝试分配新批次
    if (freeBlocks_.empty()) {
        // 修复整数溢出：安全计算可用块数
        size_t blocksPerChunk = 8192 / blockSize_;
        size_t usedBlocks = allBlocks_.size() * blocksPerChunk;
        size_t availableBlocks = (usedBlocks >= maxBlocks_) ? 0 : (maxBlocks_ - usedBlocks);
        size_t batchSize = std::min<size_t>(100, availableBlocks);
        
        if (batchSize == 0 || !allocateNewBatch(batchSize)) {
            spdlog::warn("Memory pool allocation failed: no free blocks and can't allocate new batch");
            return nullptr;
        }
    }
    
    void* ptr = freeBlocks_.top();
    freeBlocks_.pop();
    
    // 更新统计
    totalAllocated_++;
    currentInUse_++;
    peakUsage_.store(std::max(peakUsage_.load(), currentInUse_.load()));
    
    return ptr;
}

void MemoryPool::deallocate(void* ptr) {
    if (!ptr) return;
    
    std::lock_guard<std::mutex> lock(mutex_);
    freeBlocks_.push(ptr);
    
    // 更新统计
    totalDeallocated_++;
    currentInUse_--;
}

MemoryPool::Stats MemoryPool::getStats() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    return Stats{
        totalAllocated_.load(),
        totalDeallocated_.load(),
        currentInUse_.load(),
        peakUsage_.load(),
        allBlocks_.size() * (8192 / blockSize_),  // 估算总块数
        freeBlocks_.size()
    };
}

bool MemoryPool::preallocate(size_t count) {
    std::lock_guard<std::mutex> lock(mutex_);
    return allocateNewBatch(count);
}

bool MemoryPool::allocateNewBatch(size_t count) {
    if (count == 0) return true;
    
    // 计算需要多少大块内存
    const size_t blocksPerChunk = 8192 / blockSize_;  // 每8KB分配一个大块
    const size_t chunksNeeded = (count + blocksPerChunk - 1) / blocksPerChunk;
    
    for (size_t i = 0; i < chunksNeeded; ++i) {
        void* chunk = std::aligned_alloc(64, 8192);  // 64字节对齐，8KB大块
        if (!chunk) {
            spdlog::error("Failed to allocate memory chunk");
            return false;
        }
        
        allBlocks_.push_back(chunk);
        
        // 将大块切分为小块并加入空闲列表
        char* ptr = static_cast<char*>(chunk);
        for (size_t j = 0; j < blocksPerChunk && (i * blocksPerChunk + j) < count; ++j) {
            freeBlocks_.push(ptr + j * blockSize_);
        }
    }
    
    spdlog::debug("Allocated {} chunks, {} blocks for memory pool (blockSize={})", 
                  chunksNeeded, count, blockSize_);
    return true;
}

// 全局内存池管理器实现
GlobalMemoryPools& GlobalMemoryPools::getInstance() {
    static GlobalMemoryPools instance;
    return instance;
}

MemoryPool* GlobalMemoryPools::getPool(size_t size) {
    if (size <= TCP_CONNECTION) {
        return tcpConnectionPool_.get();
    } else if (size <= SMALL_BUFFER) {
        return smallPool_.get();
    } else if (size <= HTTP_REQUEST) {
        return httpRequestPool_.get();
    } else if (size <= MEDIUM_BUFFER) {
        return mediumPool_.get();
    } else {
        return largePool_.get();
    }
}

GlobalMemoryPools::GlobalMemoryPools() {
    spdlog::info("Initializing global memory pools");
    
    // 创建不同大小的内存池
    tcpConnectionPool_ = std::make_unique<MemoryPool>(TCP_CONNECTION, 200, 10000);
    smallPool_ = std::make_unique<MemoryPool>(SMALL_BUFFER, 100, 5000);
    httpRequestPool_ = std::make_unique<MemoryPool>(HTTP_REQUEST, 150, 8000);
    mediumPool_ = std::make_unique<MemoryPool>(MEDIUM_BUFFER, 50, 2000);
    largePool_ = std::make_unique<MemoryPool>(LARGE_BUFFER, 20, 500);
    
    spdlog::info("Global memory pools initialized successfully");
}

GlobalMemoryPools::~GlobalMemoryPools() {
    spdlog::info("Destroying global memory pools");
    
    // 输出统计信息
    auto printStats = [](const std::string& name, MemoryPool* pool) {
        auto stats = pool->getStats();
        spdlog::info("{} pool stats: allocated={}, deallocated={}, peak={}, current={}", 
                     name, stats.totalAllocated, stats.totalDeallocated, 
                     stats.peakUsage, stats.currentInUse);
    };
    
    printStats("TCP Connection", tcpConnectionPool_.get());
    printStats("Small Buffer", smallPool_.get());
    printStats("HTTP Request", httpRequestPool_.get());
    printStats("Medium Buffer", mediumPool_.get());
    printStats("Large Buffer", largePool_.get());
}
