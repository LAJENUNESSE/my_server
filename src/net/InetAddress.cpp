#include "InetAddress.h"
#include <cstring>

InetAddress::InetAddress(const std::string &ip, uint16_t port) 
{
    bzero(&addr_, sizeof(addr_));
    addr_.sin_family = AF_INET;
    addr_.sin_port = htons(port);
    // 将字符串形式的 IP 地址转换为网络字节序
    if (inet_pton(AF_INET, ip.c_str(), &addr_.sin_addr) <= 0)
    {
        // 在实际项目中，这里应该记录日志或抛出异常
    }
}

// 【新增】新构造函数的实现
InetAddress::InetAddress(uint16_t port, const std::string &ip)
{
    bzero(&addr_, sizeof(addr_));
    addr_.sin_family = AF_INET;
    addr_.sin_port = htons(port);
    if (inet_pton(AF_INET, ip.c_str(), &addr_.sin_addr) <= 0)
    {
        // 在实际项目中，这里应该记录日志或抛出异常
    }
}

std::string InetAddress::toIp() const
{
    char buf[64] = {0};
    // 将网络字节序的 IP 地址转换为字符串形式
    inet_ntop(AF_INET, &addr_.sin_addr, buf, sizeof(buf));
    return buf;
}

std::string InetAddress::toIpPort() const
{
    char buf[64] = {0};
    inet_ntop(AF_INET, &addr_.sin_addr, buf, sizeof(buf));
    size_t end = strlen(buf);
    uint16_t port = ntohs(addr_.sin_port);
    // 拼接 IP 和端口
    sprintf(buf + end, ":%u", port);
    return buf;
}

uint16_t InetAddress::toPort() const
{
    return ntohs(addr_.sin_port);
}