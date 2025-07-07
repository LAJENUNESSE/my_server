#pragma once

#include <openssl/ssl.h>
#include <openssl/err.h>
#include <memory>
#include <string>
#include "spdlog/spdlog.h"

// SSL 上下文管理类
class SslContext
{
public:
    SslContext()
    {
        // SSL_CTX_new 创建一个 SSL_CTX 对象
        ctx_ = SSL_CTX_new(TLS_server_method());
        if (!ctx_)
        {
            spdlog::critical("SSL_CTX_new error");
            exit(EXIT_FAILURE);
        }

        // 【关键修复】添加额外的 SSL 配置
        // 建议服务器至少支持 TLSv1.2
        SSL_CTX_set_min_proto_version(ctx_, TLS1_2_VERSION);
        // 自动选择一个椭圆曲线，用于密钥交换
        SSL_CTX_set_ecdh_auto(ctx_, 1);
    }

    ~SslContext()
    {
        if (ctx_)
        {
            SSL_CTX_free(ctx_);
        }
    }

    // 加载证书和私钥
    void loadCertificate(const std::string &cert_path, const std::string &key_path)
    {
        if (SSL_CTX_use_certificate_file(ctx_, cert_path.c_str(), SSL_FILETYPE_PEM) <= 0)
        {
            spdlog::critical("SSL_CTX_use_certificate_file error");
            ERR_print_errors_fp(stderr);
            exit(EXIT_FAILURE);
        }
        if (SSL_CTX_use_PrivateKey_file(ctx_, key_path.c_str(), SSL_FILETYPE_PEM) <= 0)
        {
            spdlog::critical("SSL_CTX_use_PrivateKey_file error");
            ERR_print_errors_fp(stderr);
            exit(EXIT_FAILURE);
        }
        if (SSL_CTX_check_private_key(ctx_) != 1)
        {
            spdlog::critical("Private key does not match the public certificate");
            exit(EXIT_FAILURE);
        }
    }

    SSL_CTX *get() const { return ctx_; }

private:
    SSL_CTX *ctx_;
};