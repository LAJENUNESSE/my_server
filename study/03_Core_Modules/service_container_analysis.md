# 核心模块解析: ServiceContainer

**文件路径**: `src/base/ServiceContainer.cpp` 和 `src/base/ServiceContainer.h`

`ServiceContainer` 是整个应用业务层架构的基石。它是一个依赖注入（Dependency Injection, DI）容器，负责解耦各个服务模块，并管理它们的生命周期。

## 1. 核心职责

`ServiceContainer` 的核心职责是 **集中管理应用中所有服务实例**。它扮演着“服务工厂”和“服务注册中心”的角色。

1.  **服务注册**: 允许应用在启动时，将各种服务（如 `DatabaseService`, `CacheService` 等）的实例或它们的工厂函数注册到容器中。
2.  **服务解析/提供**: 应用中的任何模块都可以向容器请求一个特定类型的服务实例，而无需关心该实例是如何被创建或其具体依赖。
3.  **生命周期管理**: 容器通过 `std::shared_ptr` 控制着所有单例服务的生命周期。只要容器存在，服务就不会被销毁。
4.  **解耦模块**: 通过将服务的创建和依赖关系的管理集中化，`ServiceContainer` 极大地降低了不同服务模块之间的耦合度。一个服务不再需要 `#include` 并直接构造另一个服务，只需向容器请求即可。

## 2. 内存管理策略

`ServiceContainer` 的内存管理完全建立在 **`std::shared_ptr`** 之上，这是一种清晰且安全的设计。

*   **共享所有权**: 当一个服务被注册为单例或通过工厂首次创建时，容器内部会持有一个指向该服务实例的 `std::shared_ptr`。当其他模块通过 `getService<T>()` 请求此服务时，它们会获得该 `std::shared_ptr` 的一个副本。
*   **自动生命周期**: 这种共享所有权机制确保了服务实例会一直存活，直到容器被销毁（或 `clear()`）**并且**所有使用该服务的模块都释放了它们的 `shared_ptr` 副本。这有效地防止了悬挂指针和内存泄漏。
*   **类型擦除与恢复**: 在容器内部，服务指针被存储为 `std::shared_ptr<void>`，这是一种被称为“类型擦除”的技术，允许异构类型的指针存放在同一个标准容器中。在 `getService<T>()` 时，通过 `std::static_pointer_cast<T>` 将 `void` 指针安全地转换回其原始的、具体的服务类型 `std::shared_ptr<T>`。

## 3. 设计模式与并发策略

### 设计模式

*   **依赖注入 (Dependency Injection)**: 这是该类的核心设计模式。它反转了传统的依赖关系，不是由服务自己创建依赖，而是由外部容器“注入”依赖。
*   **服务定位器 (Service Locator)**: 从使用方式上看，它也扮演了服务定位器的角色，提供了一个全局可访问的点来查找服务。
*   **单例模式 (Singleton)**: 容器自身通常作为一个单例存在于应用中。更重要的是，它为注册的服务强制实现了**单例范围**——即对于任何一个给定的服务类型 `T`，整个应用在任何时候获取到的都是同一个实例。即使是通过工厂注册，工厂也只会被调用一次，其结果被缓存并复用。

### 并发处理策略

`ServiceContainer` 类本身 **不是线程安全的**。它的内部 `std::unordered_map` 成员没有被任何互斥锁保护。

这隐含了一种明确的、必须遵守的并发使用模式：**启动时写入，运行时读取 (Write-at-Startup, Read-at-Runtime)**。

1.  **注册阶段**: 所有的 `registerSingleton` 和 `registerFactory` 调用都应该在应用的**单线程启动阶段**完成。此时没有并发访问，可以安全地向 `map` 中写入数据。
2.  **使用阶段**: 一旦应用服务器开始处理并发请求，就不应再有任何写操作（注册或清除）。来自不同线程的 `getService()` 调用是安全的，因为它们只对 `map` 进行并发的读操作，这不会导致数据竞争。

这种策略在依赖注入容器的实现中非常普遍，因为它高效且能满足绝大多数应用场景的需求。

## 4. 关键函数逻辑逐行解释

`getService<T>()` 是容器的“出口”，是所有服务消费的起点。

```cpp
template<typename T>
std::shared_ptr<T> ServiceContainer::getService() {
    // 1. 使用 C++ RTTI (运行时类型信息) 获取模板类型 T 的唯一标识符。
    //    std::type_index 是 type_info 的一个可哈希、可比较的包装器，非常适合用作 map 的键。
    std::type_index typeIdx(typeid(T));

    // 2. 首先，在已创建的单例服务 map (services_) 中查找。
    auto it = services_.find(typeIdx);
    if (it != services_.end()) {
        // 3. 如果找到，说明服务实例已存在。
        //    使用 static_pointer_cast 将存储的 shared_ptr<void> 安全地转回原始类型 shared_ptr<T>。
        return std::static_pointer_cast<T>(it->second);
    }

    // 4. 如果单例 map 中没有，接着在工厂 map (factories_) 中查找。
    auto factoryIt = factories_.find(typeIdx);
    if (factoryIt != factories_.end()) {
        // 5. 如果找到工厂函数，就调用它来创建服务实例。
        //    工厂返回的是 shared_ptr<void>。
        auto serviceVoidPtr = factoryIt->second();
        //    需要先将其转回具体的 shared_ptr<T>。
        auto service = std::static_pointer_cast<T>(serviceVoidPtr);

        // 6. 【关键】将首次创建的实例缓存到单例 map (services_) 中。
        //    这确保了对于同一个服务类型，工厂只会被调用一次，实现了单例语义。
        services_[typeIdx] = service;
        return service;
    }

    // 7. 如果两个 map 中都找不到，说明该服务从未被注册。
    //    抛出运行时异常，清晰地向上层报告错误。
    throw std::runtime_error("Service not registered: " + std::string(typeid(T).name()));
}
```
