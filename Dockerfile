# ==============================================================================
# Multi-stage Dockerfile for C++ HTTP Server with Enterprise Features
# ==============================================================================

# 第一阶段：构建阶段 (Build Stage)
# 使用包含完整编译工具链的镜像
FROM ubuntu:22.04 AS builder

# 设置环境变量避免交互式安装
ENV DEBIAN_FRONTEND=noninteractive
ENV TZ=UTC

# 安装构建依赖
RUN apt-get update && apt-get install -y \
    build-essential \
    cmake \
    git \
    pkg-config \
    curl \
    zip \
    unzip \
    tar \
    ca-certificates \
    bison \
    flex \
    && rm -rf /var/lib/apt/lists/*

# 安装vcpkg包管理器
RUN git clone https://github.com/Microsoft/vcpkg.git /opt/vcpkg \
    && /opt/vcpkg/bootstrap-vcpkg.sh \
    && ln -s /opt/vcpkg/vcpkg /usr/local/bin/vcpkg

# 设置vcpkg环境变量
ENV VCPKG_ROOT=/opt/vcpkg
ENV PATH="${VCPKG_ROOT}:${PATH}"

# 创建工作目录
WORKDIR /app

# 复制vcpkg.json和CMakeLists.txt（如果存在）用于依赖缓存
COPY vcpkg.json* CMakeLists.txt ./

# 预安装依赖包（利用Docker缓存层）
RUN vcpkg install nlohmann-json spdlog gtest

# 复制项目源代码
COPY . .

# 创建构建目录并编译项目
RUN mkdir -p build && cd build \
    && cmake .. -DCMAKE_TOOLCHAIN_FILE=/opt/vcpkg/scripts/buildsystems/vcpkg.cmake \
    && make -j$(nproc) my_server_app

# 验证构建产物存在
RUN ls -la build/my_server_app

# ==============================================================================
# 第二阶段：运行阶段 (Runtime Stage)
# ==============================================================================

FROM ubuntu:22.04 AS runtime

# 设置环境变量
ENV DEBIAN_FRONTEND=noninteractive
ENV TZ=UTC

# 安装运行时依赖（只安装必要的库）
RUN apt-get update && apt-get install -y \
    libssl3 \
    libstdc++6 \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/* \
    && apt-get clean

# 创建非root用户用于安全运行
RUN groupadd -r appuser && useradd -r -g appuser appuser

# 创建应用目录
WORKDIR /app

# 从构建阶段复制可执行文件
COPY --from=builder /app/build/my_server_app ./
COPY --from=builder /app/server.json ./
COPY --from=builder /app/www ./www/

# 设置文件权限
RUN chown -R appuser:appuser /app

# 切换到非root用户
USER appuser

# 暴露端口（从配置文件读取，默认9999）
EXPOSE 9999

# 健康检查
HEALTHCHECK --interval=30s --timeout=3s --start-period=5s --retries=3 \
    CMD curl -f http://localhost:9999/health || exit 1

# 设置启动命令
CMD ["./my_server_app"]
