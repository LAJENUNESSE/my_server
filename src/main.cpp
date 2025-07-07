#include "net/TcpServer.h"
#include "net/EventLoop.h"
#include "net/InetAddress.h"
#include "net/TcpConnection.h"
#include "net/HttpRequest.h"
#include "net/HttpResponse.h"
#include "base/Config.h"
#include "spdlog/spdlog.h"
#include <string>
#include <functional>
#include <fstream>
#include <sstream>
#include <sys/stat.h>

std::string getMimeType(const std::string &path)
{
    if (path.ends_with(".html"))
        return "text/html; charset=utf-8";
    if (path.ends_with(".css"))
        return "text/css; charset=utf-8";
    if (path.ends_with(".js"))
        return "application/javascript; charset=utf-8";
    if (path.ends_with(".png"))
        return "image/png";
    if (path.ends_with(".jpg"))
        return "image/jpeg";
    if (path.ends_with(".jpeg"))
        return "image/jpeg";
    if (path.ends_with(".gif"))
        return "image/gif";
    return "application/octet-stream";
}

void onConnection(const std::shared_ptr<TcpConnection> &conn)
{
    if (conn->connected())
    {
        // spdlog::info("Connection UP : {}", conn->peerAddress().toIpPort());
    }
    else
    {
        // spdlog::info("Connection DOWN : {}", conn->peerAddress().toIpPort());
    }
}

void onHttpRequest(const std::shared_ptr<TcpConnection> &conn, const HttpRequest &req)
{
    std::string path = req.path();
    if (path == "/")
    {
        path = "/index.html";
    }

    std::string filePath = "www" + path;
    HttpResponse response(false);

    struct stat st;
    if (stat(filePath.c_str(), &st) == 0)
    {
        if (S_ISREG(st.st_mode))
        {
            std::ifstream file(filePath, std::ios::in | std::ios::binary);
            if (file)
            {
                // 1. 将文件指针移到末尾，获取文件大小
                file.seekg(0, std::ios::end);
                size_t fileSize = file.tellg();
                // 2. 将文件指针移回开头
                file.seekg(0, std::ios::beg);

                // 3. 读取文件到 body 字符串
                std::string body;
                body.resize(fileSize);         // 预先分配好内存
                file.read(&body[0], fileSize); // 直接读取二进制数据

                response.setStatusCode(HttpResponse::k200Ok);
                response.setStatusMessage("OK");
                response.setContentType(getMimeType(filePath));
                response.setBody(body);
            }
            else
            {
                response.setStatusCode(HttpResponse::k500InternalError);
                response.setStatusMessage("Internal Server Error");
            }
        }
        else
        {
            response.setStatusCode(HttpResponse::k403Forbidden);
            response.setStatusMessage("Forbidden");
        }
    }
    else
    {
        response.setStatusCode(HttpResponse::k404NotFound);
        response.setStatusMessage("Not Found");
    }

    // 【核心新增】在发送响应前，记录访问日志
    // 格式: [客户端IP:端口] "方法 路径 版本" 状态码 响应大小
    spdlog::info("{} \"{} {} {}\" {} {}",
                 conn->peerAddress().toIpPort(),
                 req.methodToString(),
                 req.path(),
                 req.versionToString(),
                 static_cast<int>(response.statusCode()),
                 response.body().size());

    Buffer buf;
    response.appendToBuffer(&buf);
    conn->send(buf.retrieveAllAsString());

    if (response.closeConnection())
    {
        conn->shutdown();
    }
}

int main(int argc, char *argv[])
{
    // 设置日志格式，更像标准的 access.log
    spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] %v");

    Config::instance().load("server.json");

    EventLoop loop;
    InetAddress listenAddr(Config::instance().getPort());
    TcpServer server(&loop, listenAddr, "StaticHttpServer");

    server.setConnectionCallback(onConnection);
    server.setMessageCallback(onHttpRequest);
    server.setThreadNum(Config::instance().getThreadNum());

    server.start();
    loop.loop();

    return 0;
}