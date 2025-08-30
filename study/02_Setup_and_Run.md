# 02. 环境搭建与运行指南

本指南提供了编译和运行此项目所需的详细步骤，包括系统依赖、外部服务配置、编译流程和运行方法。

## 1. 前置要求

在开始之前，请确保您的开发环境中已安装以下软件和服务。

### 1.1 系统与工具
*   **操作系统**: Linux (推荐) 或 macOS。
*   **C++ 编译器**: 支持 C++20 标准 (例如 GCC 10+, Clang 12+)。
*   **CMake**: 版本 3.20 或更高。
*   **Git**: 用于克隆代码库。
*   **vcpkg**: C++ 包管理器，用于安装项目依赖。

### 1.2 外部服务 (关键)
本项目在运行时需要连接以下两个服务。请确保它们已正确安装、运行，并且网络可访问。

*   **PostgreSQL**: 关系型数据库。
*   **Redis**: 内存数据库，用于缓存。

## 2. 环境配置

### 步骤 1: 克隆代码库
```bash
git clone https://github.com/LAJENUNESSE/my_server.git
cd my_server
```

### 步骤 2: 安装与配置 vcpkg
如果您尚未安装 vcpkg，请先根据 [vcpkg 官方文档](https://vcpkg.io/en/getting-started.html) 进行安装。建议将其安装在用户主目录或一个通用位置。

安装后，设置环境变量 `VCPKG_ROOT` 指向您的 vcpkg 安装路径，这有助于 CMake 自动找到它。
```bash
# 示例 (请替换为您的实际路径)
export VCPKG_ROOT=/path/to/your/vcpkg
export PATH="$VCPKG_ROOT:$PATH"
```

### 步骤 3: 安装 C++ 依赖库
项目根目录下的 `vcpkg.json` 文件声明了所有必需的 C++ 库。vcpkg 可以自动读取此文件并安装所有依赖。
```bash
# 在项目根目录下运行
vcpkg install
```

### 步骤 4: 配置 `server.json`
`server.json` 文件包含了服务的端口、数据库和 Redis 的连接信息。在 **本地非 Docker 环境**下编译和运行时，您需要修改此文件：

将 `database.host` 和 `redis.host` 的值从 `"host.docker.internal"` 修改为 `"localhost"` 或 `127.0.0.1`。

```json
{
    "port": 9999,
    "thread_num": 4,
    "database": {
        "host": "localhost",  // <-- 修改这里
        "port": 5432,
        "name": "my_server_db",
        "user": "postgres",
        "password": "postgres"
        // ...
    },
    "redis": {
        "host": "localhost",  // <-- 修改这里
        "port": 6379,
        "password": ""
        // ...
    }
}
```
请确保 PostgreSQL 和 Redis 的端口、数据库名、用户名和密码与您的本地配置相匹配。

## 3. 编译与运行 (本地)

### 步骤 1: 使用 CMake 配置和构建
```bash
# 创建构建目录
mkdir build && cd build

# 运行 CMake 配置 (它会自动使用 vcpkg 工具链)
# 如果 VCPKG_ROOT 环境变量已设置, CMake 会自动找到工具链文件
# 如果没有, 需要手动指定: -DCMAKE_TOOLCHAIN_FILE=$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake
cmake ..

# 使用 make 编译项目
make -j$(nproc)
```

### 步骤 2: 运行测试 (可选但推荐)
构建完成后，可以运行测试套件以确保所有功能正常。
```bash
# 在 build 目录下运行
./my_server_tests
```

### 步骤 3: 启动服务
```bash
# 在 build 目录下运行
./my_server_app
```
如果一切顺利，服务器将在 `server.json` 中配置的端口（默认为 9999）上启动。

## 4. Docker 部署 (可选)

项目也支持使用 Docker 进行容器化部署，这可以简化环境依赖问题。

### 步骤 1: 构建 Docker 镜像
```bash
# 在项目根目录下运行
docker build -t my-server:latest .
```

### 步骤 2: 运行 Docker 容器
此命令将启动服务器，并将容器的 9999 端口映射到主机的 9999 端口。
```bash
docker run -p 9999:9999 my-server:latest
```
**注意**: 在 Docker 中运行时，`server.json` 中的 `host.docker.internal` 是有效的，它允许容器访问宿主机上运行的 PostgreSQL 和 Redis 服务。您无需修改此配置。
