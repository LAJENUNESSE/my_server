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
#include <sys/stat.h> // For stat()

// 根据文件扩展名获取 MIME 类型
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
    // 默认类型
    return "application/octet-stream";
}

void onConnection(const std::shared_ptr<TcpConnection> &conn)
{
    if (conn->connected())
    {
        spdlog::info("Connection UP : {}", conn->peerAddress().toIpPort());
    }
    else
    {
        spdlog::info("Connection DOWN : {}", conn->peerAddress().toIpPort());
    }
}

// HTTP 请求到来的回调
void onHttpRequest(const std::shared_ptr<TcpConnection> &conn, const HttpRequest &req)
{
    std::string path = req.path();
    spdlog::info("Receive request for path: {}", path);

    // 如果请求根目录，默认返回 index.html
    if (path == "/")
    {
        path = "/index.html";
    }

    // 构建本地文件路径
    std::string filePath = "www" + path;

    HttpResponse response(false);

    // 检查文件是否存在
    struct stat st;
    if (stat(filePath.c_str(), &st) == 0)
    {
        // 判断是否为常规文件
        if (S_ISREG(st.st_mode))
        {
            std::ifstream file(filePath, std::ios::in | std::ios::binary);
            if (file)
            {
                std::stringstream ss;
                ss << file.rdbuf();

                response.setStatusCode(HttpResponse::k200Ok);
                response.setStatusMessage("OK");
                response.setContentType(getMimeType(filePath));
                response.setBody(ss.str());
            }
            else
            {
                // 文件存在但无法打开
                response.setStatusCode(HttpResponse::k500InternalError);
                response.setStatusMessage("Internal Server Error");
                response.setBody("<html><body><h1>500 - Internal Server Error</h1></body></html>");
            }
        }
        else
        {
            // 请求的是一个目录或其他非普通文件
            response.setStatusCode(HttpResponse::k403Forbidden);
            response.setStatusMessage("Forbidden");
            response.setBody("<html><body><h1>403 - Forbidden</h1></body></html>");
        }
    }
    else
    { // 文件不存在
        response.setStatusCode(HttpResponse::k404NotFound);
        response.setStatusMessage("Not Found");
        response.setBody("<html><body><h1>404 - Not Found</h1></body></html>");
    }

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