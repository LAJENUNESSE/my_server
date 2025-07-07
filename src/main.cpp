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
#include <map>
#include <mutex>

// 全局的、线程安全的指标“账本”
std::mutex g_mutex;
std::map<std::string, int> g_requestCounts;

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
    return "application/octet-stream";
}

// 连接回调
void onConnection(const std::shared_ptr<TcpConnection> &conn)
{
    // 暂时保持安静，让日志更聚焦
}

// HTTP 请求到来的回调
void onHttpRequest(const std::shared_ptr<TcpConnection> &conn, const HttpRequest &req)
{
    const std::string &path = req.path();
    HttpResponse response(false);

    // 优先处理 /metrics 请求
    if (path == "/metrics")
    {
        response.setStatusCode(HttpResponse::k200Ok);
        response.setStatusMessage("OK");
        response.setContentType("text/plain; version=0.0.4; charset=utf-8");

        std::stringstream ss;
        ss << "# HELP http_requests_total The total number of HTTP requests.\n";
        ss << "# TYPE http_requests_total counter\n";

        std::lock_guard<std::mutex> lock(g_mutex);
        for (const auto &pair : g_requestCounts)
        {
            ss << "http_requests_total{path=\"" << pair.first << "\"} " << pair.second << "\n";
        }
        response.setBody(ss.str());
    }
    else
    { // 处理静态文件请求
        std::string req_path = path;
        if (req_path == "/")
        {
            req_path = "/index.html";
        }

        std::string filePath = "www" + req_path;

        struct stat st;
        if (stat(filePath.c_str(), &st) == 0)
        {
            if (S_ISREG(st.st_mode))
            {
                std::ifstream file(filePath, std::ios::in | std::ios::binary);
                if (file)
                {
                    file.seekg(0, std::ios::end);
                    size_t fileSize = file.tellg();
                    file.seekg(0, std::ios::beg);
                    std::string body;
                    body.resize(fileSize);
                    file.read(&body[0], fileSize);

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
    }

    // 记录访问日志
    spdlog::info("{} \"{} {} {}\" {} {}",
                 conn->peerAddress().toIpPort(),
                 req.methodToString(),
                 req.path(),
                 req.versionToString(),
                 static_cast<int>(response.statusCode()),
                 response.body().size());

    // 更新指标计数器
    if (path != "/metrics")
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_requestCounts[req.path()]++;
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
    spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] %v");
    Config::instance().load("server.json");
    EventLoop loop;
    InetAddress listenAddr(Config::instance().getPort());
    TcpServer server(&loop, listenAddr, "HttpMetricsServer", true);
    server.setConnectionCallback(onConnection);
    server.setMessageCallback(onHttpRequest);
    server.setThreadNum(Config::instance().getThreadNum());
    server.start();
    loop.loop();
    return 0;
}