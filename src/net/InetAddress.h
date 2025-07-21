#pragma once

#include <arpa/inet.h>
#include <string>

// 封装 socket 地址类型
class InetAddress
{
public:
    // 构造函数，接受 IP(可选) 和 Port
    explicit InetAddress(const std::string &ip = "127.0.0.1", uint16_t port = 0);
    // 构造函数，只接受 Port，IP 默认为 "0.0.0.0"
    explicit InetAddress(uint16_t port, const std::string &ip = "0.0.0.0");
    // 构造函数，接受 C 风格的 sockaddr_in 结构体
    explicit InetAddress(const sockaddr_in &addr) : addr_(addr) {}

    // 获取 IP 地址
    std::string toIp() const;
    // 获取 IP:Port 格式的地址
    std::string toIpPort() const;
    // 获取端口号
    uint16_t toPort() const;

    // 获取底层的 sockaddr_in 结构体指针
    const sockaddr_in *getSockAddr() const { return &addr_; }

private:
    sockaddr_in addr_{};
};