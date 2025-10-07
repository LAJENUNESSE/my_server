# My Server 编译指南

## 📋 前置要求

### 系统要求
- **操作系统**: Linux (推荐 Ubuntu 20.04+)
- **编译器**: GCC 9.0+ 或 Clang 10.0+
- **CMake**: 3.15+
- **内存**: 至少 4GB RAM (推荐 8GB+)
- **磁盘空间**: 至少 2GB 可用空间

### 必需工具
```bash
# Ubuntu/Debian 系统
sudo apt update
sudo apt install -y build-essential cmake git curl zip unzip tar

# CentOS/RHEL 系统  
sudo yum groupinstall "Development Tools"
sudo yum install cmake git curl zip unzip tar
```

## 🔧 依赖管理

本项目使用 **vcpkg** 进行依赖管理，所有第三方库会自动下载和编译。

### 主要依赖库
- **nlohmann-json**: JSON 处理
- **spdlog**: 结构化日志
- **opentelemetry-cpp**: 分布式追踪
- **prometheus-cpp**: 指标监控
- **civetweb**: HTTP 服务器
- **hiredis & redis-plus-plus**: Redis 客户端
- **libpqxx**: PostgreSQL 客户端
- **gtest**: 单元测试

## 🚀 编译步骤

### 1. 克隆项目
```bash
git clone <repository-url>
cd my_server
```

### 2. 创建构建目录
```bash
mkdir -p build
cd build
```

### 3. 配置项目
```bash
# 配置 CMake (首次运行会自动下载 vcpkg 和所有依赖)
cmake ..
```

**注意**: 首次配置会花费较长时间（10-30分钟），因为需要:
- 下载并设置 vcpkg
- 编译所有第三方依赖库
- 生成项目文件

### 4. 编译项目
```bash
# 使用多线程编译（推荐）
make -j$(nproc)

# 或者指定线程数
make -j4
```

### 5. 验证编译
```bash
# 检查可执行文件
ls -la my_server_app my_server_tests

# 运行测试
./my_server_tests
```

## 🏃 运行服务器

### 基本运行
```bash
# 从项目根目录运行（重要！）
cd ..  # 回到项目根目录
cp build/server.json .  # 复制配置文件
./build/my_server_app
```

### 配置文件
默认配置文件 `server.json`:
```json
{
    "port": 9999,
    "thread_num": 4,
    "web_root": "www",
    "rate_limit": {
        "capacity": 10.0,
        "rate": 1.0
    }
}
```

- `web_root`: 静态资源根目录（可相对或绝对路径），默认 `www`。

### 验证运行
```bash
# 测试 HTTP 服务
curl http://localhost:9999/health

# 测试聊天页面
curl http://localhost:9999/chat.html
```

### 静态资源目录解析顺序（自动探测）
- 环境变量 `WEB_ROOT`（最高优先级），示例：`WEB_ROOT=/opt/site ./build/my_server_app`
- 配置项 `web_root`（相对路径按当前工作目录解析）
- 当前工作目录下的 `www/`
- 可执行文件目录的上一级 `../www`
- 回退到配置值或默认值 `www`

说明：推荐从仓库根目录运行（`./build/my_server_app`）。若必须在 `build/` 内运行，自动探测会定位到上级的 `www/`，也可用 `WEB_ROOT` 显式覆盖。

## 🧪 测试指南

### 运行所有测试
```bash
cd build
./my_server_tests
```

### 运行特定测试
```bash
# 运行线程池测试
./my_server_tests --gtest_filter="ThreadPoolTest.*"

# 运行基准测试
./baseline_test
```

### 手动功能测试
1. 启动服务器
2. 打开浏览器访问 `http://localhost:9999/chat.html`
3. 注册/登录账号
4. 测试多人聊天功能

## 🐛 常见问题

### 编译问题

**Q: cmake 配置失败，提示找不到依赖**
```bash
A: 删除 build 目录重新编译
rm -rf build
mkdir build && cd build
cmake ..
```

**Q: vcpkg 下载缓慢**
```bash
A: 设置代理或使用镜像
export HTTP_PROXY=http://proxy:port
export HTTPS_PROXY=http://proxy:port
```

**Q: 编译内存不足**
```bash
A: 减少并行编译线程
make -j2  # 或者 make -j1
```

### 运行问题

**Q: 服务器启动后访问 404**
```bash
A: 现在已支持自动探测静态目录，通常在 build/ 内运行也可正常访问。
推荐做法：从项目根目录运行
cd /path/to/my_server && ./build/my_server_app

若自定义目录或遇到路径异常，可显式指定：
WEB_ROOT=/absolute/path/to/www ./build/my_server_app
```

**Q: WebSocket 连接失败**
```bash
A: 检查防火墙设置，确保 9999 端口开放
sudo ufw allow 9999
```

**Q: 段错误 (Segmentation fault)**
```bash
A: 已修复WebSocket连接中的空指针访问问题，请重新编译
cd build && make -j4
# 确保从项目根目录启动
cd .. && ./build/my_server_app
```

**Q: WebSocket连接后服务器崩溃**
```bash
A: 这是空指针访问问题，已在最新版本修复
问题：WebSocketManager中访问空的tcpConnection指针
修复：添加空指针检查，确保安全访问
```

## 📁 项目结构

```
my_server/
├── src/                    # 源代码
│   ├── base/              # 基础组件
│   ├── net/               # 网络模块
│   └── main.cpp           # 主程序入口
├── tests/                 # 测试代码
├── www/                   # 静态文件
├── build/                 # 构建目录
├── CMakeLists.txt         # CMake 配置
├── vcpkg.json            # 依赖配置
└── server.json           # 服务器配置
```

## 🔧 开发环境

### 推荐 IDE
- **VS Code** + C/C++ 插件
- **CLion**
- **Qt Creator**

### 调试配置
```bash
# Debug 模式编译
cd build
cmake -DCMAKE_BUILD_TYPE=Debug ..
make -j4

# 使用 gdb 调试
gdb ./my_server_app
```

### 代码格式化
```bash
# 安装 clang-format
sudo apt install clang-format

# 格式化代码
find src -name "*.cpp" -o -name "*.h" | xargs clang-format -i
```

## 📈 性能优化

### Release 模式编译
```bash
cd build
cmake -DCMAKE_BUILD_TYPE=Release ..
make -j4
```

### 性能分析
```bash
# 使用 perf 分析性能
perf record ./my_server_app
perf report

# 使用 valgrind 检查内存泄漏
valgrind --tool=memcheck --leak-check=full ./my_server_app
```

## 🚀 部署建议

### 生产环境配置
- 使用 Release 模式编译
- 配置适当的线程数（通常为 CPU 核数）
- 启用日志文件而非控制台输出
- 配置反向代理 (Nginx/Apache)
- 设置系统服务 (systemd)

### Docker 部署
```bash
# 构建 Docker 镜像
docker build -t my_server .

# 运行容器
docker run -p 9999:9999 my_server
```

## 📞 技术支持

如遇到问题，请检查:
1. 系统要求是否满足
2. 依赖是否正确安装
3. 网络连接是否正常
4. 日志输出中的错误信息

编译成功后，服务器将在 `http://localhost:9999` 提供服务，聊天功能在 `/chat.html` 页面。
