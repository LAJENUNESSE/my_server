# 示例代码：实时监控数据生成器

本目录包含一个独立的演示程序 `demo_realtime_monitoring.cpp`，它展示了如何使用项目中的核心服务（如`MetricsService`）来生成模拟的监控数据。

## 编译

由于此示例依赖于项目中的核心源代码，你需要使用以下命令从项目根目录进行编译。此命令会链接必要的源文件和库。

```bash
g++ -std=c++20 -o examples/demo_realtime_monitoring \\
    -I./src \\
    examples/demo_realtime_monitoring.cpp \\
    src/base/MetricsService.cpp \\
    src/base/StructuredLogger.cpp \\
    src/base/CacheService.cpp \\
    src/net/WebSocketManager.cpp \\
    -I/usr/include/nlohmann \\
    -lspdlog -lpthread
```

**注意:**
- 你可能需要根据你的环境调整 `spdlog` 和 `nlohmann_json` 的包含和链接标志。
- 此命令假设你在项目的根目录下运行。

## 运行

编译成功后，你可以在根目录运行生成的可执行文件：

```bash
./examples/demo_realtime_monitoring
```

程序将开始输出模拟的监控数据，并在运行约100秒或收到 `Ctrl+C` 信号后自动停止。
