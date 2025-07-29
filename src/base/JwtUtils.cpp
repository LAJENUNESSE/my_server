#include "JwtUtils.h"
#include <openssl/hmac.h>
#include <openssl/sha.h>
#include <openssl/bio.h>
#include <openssl/evp.h>
#include <openssl/buffer.h>
#include <sstream>
#include <iomanip>
#include <cstring>
#include "spdlog/spdlog.h"

namespace base {

JwtUtils::JwtUtils(const std::string& secretKey) : secretKey_(secretKey) {
    if (secretKey_.empty()) {
        throw std::invalid_argument("JWT secret key cannot be empty");
    }
}

std::string JwtUtils::generateToken(
    const std::string& userId,
    const std::string& username,
    const std::string& role,
    int expirationHours
) {
    auto now = std::chrono::system_clock::now();
    auto expires = now + std::chrono::hours(expirationHours);

    // 创建JWT头部和载荷
    std::string header = createHeader();
    std::string payload = createPayload(userId, username, role, expires, now);

    // Base64编码头部和载荷
    std::string encodedHeader = base64UrlEncode(header);
    std::string encodedPayload = base64UrlEncode(payload);

    // 创建签名数据
    std::string signatureData = encodedHeader + "." + encodedPayload;
    
    // 计算签名
    std::string signature = hmacSha256(signatureData, secretKey_);
    std::string encodedSignature = base64UrlEncode(signature);

    // 组装完整的JWT
    return encodedHeader + "." + encodedPayload + "." + encodedSignature;
}

JwtUtils::ValidationResult JwtUtils::validateToken(const std::string& token) {
    std::string header, payload, signature;
    
    // 解析JWT组件
    if (!parseJwtComponents(token, header, payload, signature)) {
        return ValidationResult::InvalidFormat;
    }

    try {
        // 重新计算签名进行验证
        std::string signatureData = header + "." + payload;
        std::string expectedSignature = hmacSha256(signatureData, secretKey_);
        std::string expectedEncodedSignature = base64UrlEncode(expectedSignature);

        if (signature != expectedEncodedSignature) {
            return ValidationResult::InvalidSignature;
        }

        // 解析载荷检查过期时间
        std::string decodedPayload = base64UrlDecode(payload);
        nlohmann::json payloadJson = nlohmann::json::parse(decodedPayload);

        if (payloadJson.contains("exp")) {
            auto expTimestamp = payloadJson["exp"].get<int64_t>();
            auto expTime = std::chrono::system_clock::from_time_t(expTimestamp);
            
            if (std::chrono::system_clock::now() > expTime) {
                return ValidationResult::Expired;
            }
        }

        return ValidationResult::Valid;
    } catch (const std::exception& e) {
        spdlog::error("JWT validation error: {}", e.what());
        return ValidationResult::InvalidClaims;
    }
}

std::optional<JwtUtils::TokenInfo> JwtUtils::parseToken(const std::string& token) {
    if (validateToken(token) != ValidationResult::Valid) {
        return std::nullopt;
    }

    std::string header, payload, signature;
    if (!parseJwtComponents(token, header, payload, signature)) {
        return std::nullopt;
    }

    try {
        std::string decodedPayload = base64UrlDecode(payload);
        nlohmann::json payloadJson = nlohmann::json::parse(decodedPayload);

        TokenInfo info;
        info.userId = payloadJson.value("sub", "");
        info.username = payloadJson.value("username", "");
        info.role = payloadJson.value("role", "");
        
        if (payloadJson.contains("exp")) {
            auto expTimestamp = payloadJson["exp"].get<int64_t>();
            info.expiresAt = std::chrono::system_clock::from_time_t(expTimestamp);
        }
        
        if (payloadJson.contains("iat")) {
            auto iatTimestamp = payloadJson["iat"].get<int64_t>();
            info.issuedAt = std::chrono::system_clock::from_time_t(iatTimestamp);
        }

        return info;
    } catch (const std::exception& e) {
        spdlog::error("JWT parsing error: {}", e.what());
        return std::nullopt;
    }
}

std::string JwtUtils::refreshToken(const std::string& token, int newExpirationHours) {
    auto tokenInfo = parseToken(token);
    if (!tokenInfo) {
        return "";
    }

    // 生成新的令牌
    return generateToken(
        tokenInfo->userId,
        tokenInfo->username,
        tokenInfo->role,
        newExpirationHours
    );
}

std::string JwtUtils::base64UrlEncode(const std::string& input) {
    BIO* bio = nullptr;
    BIO* b64 = nullptr;
    BUF_MEM* bufferPtr = nullptr;

    b64 = BIO_new(BIO_f_base64());
    bio = BIO_new(BIO_s_mem());
    bio = BIO_push(b64, bio);

    BIO_set_flags(bio, BIO_FLAGS_BASE64_NO_NL);
    BIO_write(bio, input.c_str(), static_cast<int>(input.length()));
    BIO_flush(bio);
    BIO_get_mem_ptr(bio, &bufferPtr);

    std::string encoded(bufferPtr->data, bufferPtr->length);
    BIO_free_all(bio);

    // 转换为URL安全格式
    std::replace(encoded.begin(), encoded.end(), '+', '-');
    std::replace(encoded.begin(), encoded.end(), '/', '_');
    
    // 移除填充字符
    encoded.erase(std::find(encoded.begin(), encoded.end(), '='), encoded.end());
    
    return encoded;
}

std::string JwtUtils::base64UrlDecode(const std::string& input) {
    std::string padded = input;
    
    // 恢复填充字符
    while (padded.length() % 4) {
        padded += '=';
    }
    
    // 恢复标准Base64字符
    std::replace(padded.begin(), padded.end(), '-', '+');
    std::replace(padded.begin(), padded.end(), '_', '/');

    BIO* bio = nullptr;
    BIO* b64 = nullptr;
    
    bio = BIO_new_mem_buf(padded.c_str(), static_cast<int>(padded.length()));
    b64 = BIO_new(BIO_f_base64());
    bio = BIO_push(b64, bio);
    
    BIO_set_flags(bio, BIO_FLAGS_BASE64_NO_NL);
    
    std::string decoded(padded.length(), '\0');
    int decodedLength = BIO_read(bio, &decoded[0], static_cast<int>(padded.length()));
    
    BIO_free_all(bio);
    
    if (decodedLength > 0) {
        decoded.resize(decodedLength);
    } else {
        decoded.clear();
    }
    
    return decoded;
}

std::string JwtUtils::hmacSha256(const std::string& data, const std::string& key) {
    unsigned char hash[SHA256_DIGEST_LENGTH];
    unsigned int hashLength = 0;

    HMAC(EVP_sha256(), 
         key.c_str(), static_cast<int>(key.length()),
         reinterpret_cast<const unsigned char*>(data.c_str()), data.length(),
         hash, &hashLength);

    return std::string(reinterpret_cast<char*>(hash), hashLength);
}

std::string JwtUtils::createHeader() {
    nlohmann::json header = {
        {"alg", "HS256"},
        {"typ", "JWT"}
    };
    return header.dump();
}

std::string JwtUtils::createPayload(
    const std::string& userId,
    const std::string& username,
    const std::string& role,
    const std::chrono::system_clock::time_point& expiresAt,
    const std::chrono::system_clock::time_point& issuedAt
) {
    auto expTimestamp = std::chrono::system_clock::to_time_t(expiresAt);
    auto iatTimestamp = std::chrono::system_clock::to_time_t(issuedAt);

    nlohmann::json payload = {
        {"sub", userId},        // Subject (用户ID)
        {"username", username}, // 用户名
        {"role", role},         // 角色
        {"exp", expTimestamp},  // Expiration time
        {"iat", iatTimestamp},  // Issued at
        {"iss", "my_server"}    // Issuer
    };
    
    return payload.dump();
}

bool JwtUtils::parseJwtComponents(
    const std::string& token,
    std::string& header,
    std::string& payload,
    std::string& signature
) {
    // JWT格式：header.payload.signature
    size_t firstDot = token.find('.');
    if (firstDot == std::string::npos) {
        return false;
    }

    size_t secondDot = token.find('.', firstDot + 1);
    if (secondDot == std::string::npos) {
        return false;
    }

    header = token.substr(0, firstDot);
    payload = token.substr(firstDot + 1, secondDot - firstDot - 1);
    signature = token.substr(secondDot + 1);

    return !header.empty() && !payload.empty() && !signature.empty();
}

} // namespace base
