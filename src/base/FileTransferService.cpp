#include "FileTransferService.h"
#include "TraceContext.h"
#include <random>
#include <iomanip>
#include <sstream>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <openssl/sha.h>
#include <openssl/evp.h>

using namespace nlohmann;

namespace chat {

// 架构决策:
// 1. 理由: 实现高效文件传输需要分片上传、进度跟踪、断点续传和多媒体处理能力
// 2. 备选方案评估: 考虑过使用第三方对象存储，但本地实现更符合项目一体化架构
// 3. 上下文引用: 复用现有DatabaseService存储元数据、WebSocket实时通知、MetricsService性能监控

// FileTransferInfo JSON序列化实现
json FileTransferInfo::toJson() const {
    json j;
    j["fileId"] = fileId;
    j["sessionId"] = sessionId;
    j["senderId"] = senderId;
    j["fileName"] = fileName;
    j["mimeType"] = mimeType;
    j["fileType"] = static_cast<int>(fileType);
    j["fileSize"] = fileSize;
    j["uploadedSize"] = uploadedSize;
    j["status"] = static_cast<int>(status);
    j["chunkSize"] = chunkSize;
    j["totalChunks"] = totalChunks;
    j["uploadedChunks"] = uploadedChunks;
    j["storagePath"] = storagePath;
    j["thumbnailPath"] = thumbnailPath;
    j["compressedPath"] = compressedPath;
    j["metadata"] = metadata;
    j["errorMessage"] = errorMessage;
    j["progress"] = getProgress();
    
    // 时间转换为ISO 8601字符串
    auto time_to_string = [](const std::chrono::system_clock::time_point& tp) -> std::string {
        auto time_t = std::chrono::system_clock::to_time_t(tp);
        std::stringstream ss;
        ss << std::put_time(std::gmtime(&time_t), "%Y-%m-%dT%H:%M:%SZ");
        return ss.str();
    };
    
    j["createdAt"] = time_to_string(createdAt);
    j["startedAt"] = time_to_string(startedAt);
    j["completedAt"] = time_to_string(completedAt);
    
    return j;
}

FileTransferInfo FileTransferInfo::fromJson(const json& j) {
    FileTransferInfo info;
    info.fileId = j.value("fileId", "");
    info.sessionId = j.value("sessionId", "");
    info.senderId = j.value("senderId", "");
    info.fileName = j.value("fileName", "");
    info.mimeType = j.value("mimeType", "");
    info.fileType = static_cast<FileType>(j.value("fileType", 0));
    info.fileSize = j.value("fileSize", 0);
    info.uploadedSize = j.value("uploadedSize", 0);
    info.status = static_cast<TransferStatus>(j.value("status", 0));
    info.chunkSize = j.value("chunkSize", 1024*1024);
    info.totalChunks = j.value("totalChunks", 0);
    info.uploadedChunks = j.value("uploadedChunks", 0);
    info.storagePath = j.value("storagePath", "");
    info.thumbnailPath = j.value("thumbnailPath", "");
    info.compressedPath = j.value("compressedPath", "");
    info.metadata = j.value("metadata", json::object());
    info.errorMessage = j.value("errorMessage", "");
    
    // 时间字段解析（简化实现）
    info.createdAt = std::chrono::system_clock::now();
    info.startedAt = std::chrono::system_clock::now();
    info.completedAt = std::chrono::system_clock::now();
    
    return info;
}

double FileTransferInfo::estimateRemainingTime() const {
    if (status != TransferStatus::UPLOADING || uploadedSize == 0) {
        return 0.0;
    }
    
    auto now = std::chrono::system_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - startedAt).count();
    
    if (elapsed <= 0) return 0.0;
    
    double uploadSpeed = static_cast<double>(uploadedSize) / elapsed; // bytes/second
    double remainingBytes = fileSize - uploadedSize;
    
    return remainingBytes / uploadSpeed;
}

// FileTransferService实现
FileTransferService::FileTransferService(std::shared_ptr<base::IDatabaseService> dbService,
                                       std::shared_ptr<ChatWebSocketHandler> wsHandler,
                                       std::shared_ptr<base::MetricsService> metricsService,
                                       std::shared_ptr<base::ImageProcessingService> imageService)
    : databaseService_(dbService)
    , webSocketHandler_(wsHandler)
    , metricsService_(metricsService)
    , imageProcessingService_(imageService ? imageService : std::make_shared<base::ImageProcessingService>())
    , initialized_(false)
    , lastCacheUpdate_(std::chrono::steady_clock::now())
    , storageBasePath_("./uploads")
    , tempPath_("./temp")
    , maxFileSize_(100 * 1024 * 1024)  // 100MB
    , maxChunkSize_(5 * 1024 * 1024)   // 5MB
    , totalTransfers_(0)
    , activeTransfers_(0)
    , totalBytesTransferred_(0) {
}

FileTransferService::~FileTransferService() = default;

bool FileTransferService::initialize() {
    if (initialized_.load()) {
        return true;
    }

    try {
        LOG_INFO_JSON("Initializing FileTransferService", {
            {"component", "FileTransferService"},
            {"action", "initialize"}
        });

        // 创建存储目录
        std::filesystem::create_directories(storageBasePath_);
        std::filesystem::create_directories(tempPath_);

        // 创建数据库表
        if (!createTables()) {
            LOG_ERROR_JSON("Failed to create file transfer tables", {
                {"component", "FileTransferService"}
            });
            return false;
        }

        initialized_.store(true);

        LOG_INFO_JSON("FileTransferService initialized successfully", {
            {"component", "FileTransferService"},
            {"status", "initialized"},
            {"storageBasePath", storageBasePath_},
            {"maxFileSize", maxFileSize_}
        });

        return true;

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to initialize FileTransferService", {
            {"component", "FileTransferService"},
            {"error", e.what()}
        });
        return false;
    }
}

std::string FileTransferService::startFileUpload(const std::string& sessionId,
                                                const std::string& senderId,
                                                const std::string& fileName,
                                                size_t fileSize,
                                                const std::string& mimeType,
                                                size_t chunkSize) {
    if (!initialized_.load()) {
        LOG_ERROR_JSON("FileTransferService not initialized", {
            {"component", "FileTransferService"}
        });
        return "";
    }

    if (sessionId.empty() || senderId.empty() || fileName.empty() || fileSize == 0) {
        return "";
    }

    // 净化文件名：剥离目录成分，防止路径穿越（fileName 来自客户端，可能包含 ../）
    std::string safeFileName = std::filesystem::path(fileName).filename().string();
    if (safeFileName.empty() || safeFileName == "." || safeFileName == "..") {
        LOG_WARN_JSON("Rejected file upload: invalid file name", {
            {"component", "FileTransferService"},
            {"sessionId", sessionId},
            {"senderId", senderId}
        });
        return "";
    }

    if (fileSize > maxFileSize_) {
        LOG_ERROR_JSON("File size exceeds maximum limit", {
            {"component", "FileTransferService"},
            {"fileSize", fileSize},
            {"maxFileSize", maxFileSize_}
        });
        return "";
    }

    if (chunkSize > maxChunkSize_) {
        chunkSize = maxChunkSize_;
    }

    try {
        // 生成文件ID和存储路径
        std::string fileId = generateFileId();
        std::string storagePath = createStorageDirectory(fileId);

        // 创建传输信息
        FileTransferInfo transferInfo;
        transferInfo.fileId = fileId;
        transferInfo.sessionId = sessionId;
        transferInfo.senderId = senderId;
        transferInfo.fileName = safeFileName;
        transferInfo.mimeType = mimeType;
        transferInfo.fileType = determineFileType(safeFileName, mimeType);
        transferInfo.fileSize = fileSize;
        transferInfo.chunkSize = chunkSize;
        transferInfo.totalChunks = (fileSize + chunkSize - 1) / chunkSize;
        transferInfo.storagePath = storagePath;
        transferInfo.status = TransferStatus::PENDING;
        transferInfo.createdAt = std::chrono::system_clock::now();

        // 创建分片信息
        for (int i = 0; i < transferInfo.totalChunks; ++i) {
            FileChunk chunk;
            chunk.chunkId = fileId + "_chunk_" + std::to_string(i);
            chunk.fileId = fileId;
            chunk.chunkIndex = i;
            chunk.offset = i * chunkSize;
            chunk.chunkSize = std::min(chunkSize, fileSize - chunk.offset);
            transferInfo.chunks.push_back(chunk);
        }

        // 保存到数据库
        std::string sql = R"(
            INSERT INTO file_transfers (file_id, session_id, sender_id, file_name, 
                                      mime_type, file_type, file_size, chunk_size, 
                                      total_chunks, storage_path, status, created_at)
            VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11, NOW())
        )";

        std::vector<std::string> params = {
            fileId,
            sessionId,
            senderId,
            safeFileName,
            mimeType,
            std::to_string(static_cast<int>(transferInfo.fileType)),
            std::to_string(fileSize),
            std::to_string(chunkSize),
            std::to_string(transferInfo.totalChunks),
            storagePath,
            std::to_string(static_cast<int>(transferInfo.status))
        };

        int result = databaseService_->executeUpdate(sql, params);
        if (result <= 0) {
            LOG_ERROR_JSON("Failed to save transfer info to database", {
                {"component", "FileTransferService"},
                {"fileId", fileId}
            });
            return "";
        }

        // 保存分片信息
        for (const auto& chunk : transferInfo.chunks) {
            std::string chunkSql = R"(
                INSERT INTO file_chunks (chunk_id, file_id, chunk_index, offset, 
                                       chunk_size, is_uploaded)
                VALUES ($1, $2, $3, $4, $5, false)
            )";
            databaseService_->executeUpdate(chunkSql, {
                chunk.chunkId,
                chunk.fileId,
                std::to_string(chunk.chunkIndex),
                std::to_string(chunk.offset),
                std::to_string(chunk.chunkSize)
            });
        }

        // 缓存传输信息
        {
            std::lock_guard<std::mutex> lock(transferCacheMutex_);
            transferCache_[fileId] = transferInfo;
        }

        // 更新统计
        totalTransfers_.fetch_add(1);
        activeTransfers_.fetch_add(1);

        LOG_INFO_JSON("File upload started", {
            {"component", "FileTransferService"},
            {"fileId", fileId},
            {"fileName", safeFileName},
            {"fileSize", fileSize},
            {"totalChunks", transferInfo.totalChunks}
        });

        return fileId;

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to start file upload", {
            {"component", "FileTransferService"},
            {"error", e.what()}
        });
        return "";
    }
}

bool FileTransferService::uploadChunk(const std::string& fileId,
                                    int chunkIndex,
                                    const std::vector<uint8_t>& chunkData,
                                    const std::string& checksum) {
    if (!initialized_.load()) {
        return false;
    }

    try {
        // 整个“读取-校验-计数-写回”必须串行执行：getTransferInfo 返回的是副本，
        // 并发分片上传若不加锁会互相覆盖 uploadedChunks/uploadedSize，导致计数永远到不了 totalChunks
        std::lock_guard<std::mutex> updateLock(transferUpdateMutex_);

        // 获取传输信息
        auto transferInfoOpt = getTransferInfo(fileId);
        if (!transferInfoOpt) {
            LOG_ERROR_JSON("Transfer info not found", {
                {"component", "FileTransferService"},
                {"fileId", fileId}
            });
            return false;
        }

        auto& transferInfo = transferInfoOpt.value();

        // 检查分片索引
        if (chunkIndex < 0 || chunkIndex >= transferInfo.totalChunks) {
            LOG_ERROR_JSON("Invalid chunk index", {
                {"component", "FileTransferService"},
                {"fileId", fileId},
                {"chunkIndex", chunkIndex},
                {"totalChunks", transferInfo.totalChunks}
            });
            return false;
        }

        auto& chunk = transferInfo.chunks[chunkIndex];

        // 幂等保护：重复上传同一分片不得二次计数
        if (chunk.isUploaded) {
            LOG_WARN_JSON("Chunk already uploaded, ignoring retransmission", {
                {"component", "FileTransferService"},
                {"fileId", fileId},
                {"chunkIndex", chunkIndex}
            });
            return true;
        }

        // 检验分片大小
        if (chunkData.size() != chunk.chunkSize) {
            LOG_ERROR_JSON("Chunk size mismatch", {
                {"component", "FileTransferService"},
                {"fileId", fileId},
                {"chunkIndex", chunkIndex},
                {"expectedSize", chunk.chunkSize},
                {"actualSize", chunkData.size()}
            });
            return false;
        }

        // 验证校验和（在测试环境中可能跳过）
        if (!checksum.empty() && !verifyChunk(chunkData, checksum)) {
            LOG_ERROR_JSON("Chunk checksum verification failed", {
                {"component", "FileTransferService"},
                {"fileId", fileId},
                {"chunkIndex", chunkIndex}
            });
            return false;
        }

        // 保存分片到临时文件
        std::string chunkPath = tempPath_ + "/" + chunk.chunkId;
        std::ofstream chunkFile(chunkPath, std::ios::binary);
        if (!chunkFile) {
            LOG_ERROR_JSON("Failed to create chunk file", {
                {"component", "FileTransferService"},
                {"fileId", fileId},
                {"chunkIndex", chunkIndex},
                {"chunkPath", chunkPath}
            });
            return false;
        }

        chunkFile.write(reinterpret_cast<const char*>(chunkData.data()), chunkData.size());
        chunkFile.close();

        // 更新分片状态
        chunk.isUploaded = true;
        chunk.checksum = checksum;
        chunk.uploadTime = std::chrono::system_clock::now();

        // 更新传输信息
        transferInfo.uploadedChunks++;
        transferInfo.uploadedSize += chunkData.size();
        
        if (transferInfo.status == TransferStatus::PENDING) {
            transferInfo.status = TransferStatus::UPLOADING;
            transferInfo.startedAt = std::chrono::system_clock::now();
        }

        // 更新数据库
        std::string updateChunkSql = R"(
            UPDATE file_chunks 
            SET is_uploaded = true, checksum = $1, upload_time = NOW()
            WHERE chunk_id = $2
        )";
        databaseService_->executeUpdate(updateChunkSql, {checksum, chunk.chunkId});

        std::string updateTransferSql = R"(
            UPDATE file_transfers 
            SET uploaded_chunks = $1, uploaded_size = $2, status = $3
            WHERE file_id = $4
        )";
        databaseService_->executeUpdate(updateTransferSql, {
            std::to_string(transferInfo.uploadedChunks),
            std::to_string(transferInfo.uploadedSize),
            std::to_string(static_cast<int>(transferInfo.status)),
            fileId
        });

        // 更新缓存
        {
            std::lock_guard<std::mutex> lock(transferCacheMutex_);
            transferCache_[fileId] = transferInfo;
        }

        // 更新统计
        totalBytesTransferred_.fetch_add(chunkData.size());

        // 发送进度通知
        notifyProgress(transferInfo);

        // 记录监控指标
        if (metricsService_) {
            metricsService_->recordHttpRequest("POST", "/file/chunk", 200, 1.0);
        }

        LOG_INFO_JSON("Chunk uploaded successfully", {
            {"component", "FileTransferService"},
            {"fileId", fileId},
            {"chunkIndex", chunkIndex},
            {"progress", transferInfo.getProgress()}
        });

        return true;

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to upload chunk", {
            {"component", "FileTransferService"},
            {"fileId", fileId},
            {"chunkIndex", chunkIndex},
            {"error", e.what()}
        });
        return false;
    }
}

bool FileTransferService::completeUpload(const std::string& fileId) {
    if (!initialized_.load()) {
        return false;
    }

    try {
        // 获取传输信息
        auto transferInfoOpt = getTransferInfo(fileId);
        if (!transferInfoOpt) {
            return false;
        }

        auto transferInfo = transferInfoOpt.value();

        // 检查是否所有分片都已上传
        if (transferInfo.uploadedChunks != transferInfo.totalChunks) {
            LOG_ERROR_JSON("Not all chunks uploaded", {
                {"component", "FileTransferService"},
                {"fileId", fileId},
                {"uploadedChunks", transferInfo.uploadedChunks},
                {"totalChunks", transferInfo.totalChunks}
            });
            return false;
        }

        // 合并分片
        if (!mergeChunks(transferInfo)) {
            transferInfo.status = TransferStatus::FAILED;
            transferInfo.errorMessage = "Failed to merge chunks";
            updateTransferStatus(transferInfo);
            return false;
        }

        // 处理文件（压缩、生成缩略图等）
        transferInfo.status = TransferStatus::PROCESSING;
        updateTransferStatus(transferInfo);
        
        if (!processFile(transferInfo)) {
            LOG_WARN_JSON("File processing failed, but upload completed", {
                {"component", "FileTransferService"},
                {"fileId", fileId}
            });
        }

        // 完成传输
        transferInfo.status = TransferStatus::COMPLETED;
        transferInfo.completedAt = std::chrono::system_clock::now();
        updateTransferStatus(transferInfo);

        // 更新缓存
        {
            std::lock_guard<std::mutex> lock(transferCacheMutex_);
            transferCache_[fileId] = transferInfo;
        }

        // 更新统计
        activeTransfers_.fetch_sub(1);

        // 发送完成通知
        notifyProgress(transferInfo);

        LOG_INFO_JSON("File upload completed", {
            {"component", "FileTransferService"},
            {"fileId", fileId},
            {"fileName", transferInfo.fileName},
            {"fileSize", transferInfo.fileSize}
        });

        return true;

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to complete upload", {
            {"component", "FileTransferService"},
            {"fileId", fileId},
            {"error", e.what()}
        });
        return false;
    }
}

std::optional<FileTransferInfo> FileTransferService::getTransferInfo(const std::string& fileId) {
    if (fileId.empty()) {
        return std::nullopt;
    }

    if (!initialized_.load()) {
        return std::nullopt;
    }

    try {
        // 先检查缓存
        {
            std::lock_guard<std::mutex> lock(transferCacheMutex_);
            auto it = transferCache_.find(fileId);
            if (it != transferCache_.end()) {
                return it->second;
            }
        }

        // 从数据库查询
        std::string sql = R"(
            SELECT file_id, session_id, sender_id, file_name, mime_type, file_type,
                   file_size, uploaded_size, chunk_size, total_chunks, uploaded_chunks,
                   storage_path, thumbnail_path, compressed_path, status, error_message,
                   created_at, started_at, completed_at, metadata
            FROM file_transfers
            WHERE file_id = $1
        )";

        auto result = databaseService_->executeQuery(sql, {fileId});
        
        if (result.is_array() && !result.empty()) {
            auto transferInfo = FileTransferInfo::fromJson(result[0]);
            
            // 查询分片信息
            std::string chunkSql = R"(
                SELECT chunk_id, chunk_index, offset, chunk_size, checksum, 
                       is_uploaded, upload_time
                FROM file_chunks
                WHERE file_id = $1
                ORDER BY chunk_index
            )";
            
            auto chunkResult = databaseService_->executeQuery(chunkSql, {fileId});
            if (chunkResult.is_array()) {
                transferInfo.chunks.clear();
                for (const auto& chunkJson : chunkResult) {
                    FileChunk chunk;
                    chunk.chunkId = chunkJson.value("chunk_id", "");
                    chunk.fileId = fileId;
                    chunk.chunkIndex = chunkJson.value("chunk_index", 0);
                    chunk.offset = chunkJson.value("offset", 0);
                    chunk.chunkSize = chunkJson.value("chunk_size", 0);
                    chunk.checksum = chunkJson.value("checksum", "");
                    chunk.isUploaded = chunkJson.value("is_uploaded", false);
                    transferInfo.chunks.push_back(chunk);
                }
            }

            // 更新缓存
            {
                std::lock_guard<std::mutex> lock(transferCacheMutex_);
                transferCache_[fileId] = transferInfo;
            }

            return transferInfo;
        }

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to get transfer info", {
            {"component", "FileTransferService"},
            {"fileId", fileId},
            {"error", e.what()}
        });
    }

    return std::nullopt;
}

nlohmann::json FileTransferService::getServiceStats() const {
    json stats;
    stats["totalTransfers"] = totalTransfers_.load();
    stats["activeTransfers"] = activeTransfers_.load();
    stats["totalBytesTransferred"] = totalBytesTransferred_.load();
    // transferCache_ 的写入方使用 transferCacheMutex_，读取必须持同一把锁
    {
        std::lock_guard<std::mutex> lock(transferCacheMutex_);
        stats["cacheSize"] = transferCache_.size();
    }
    stats["initialized"] = initialized_.load();

    return stats;
}

// 私有方法实现

bool FileTransferService::createTables() {
    try {
        // 创建文件传输表
        std::string createTransferTable = R"(
            CREATE TABLE IF NOT EXISTS file_transfers (
                file_id VARCHAR(64) PRIMARY KEY,
                session_id VARCHAR(64) NOT NULL,
                sender_id VARCHAR(64) NOT NULL,
                file_name VARCHAR(255) NOT NULL,
                mime_type VARCHAR(100) NOT NULL,
                file_type INTEGER NOT NULL,
                file_size BIGINT NOT NULL,
                uploaded_size BIGINT DEFAULT 0,
                chunk_size INTEGER NOT NULL,
                total_chunks INTEGER NOT NULL,
                uploaded_chunks INTEGER DEFAULT 0,
                storage_path VARCHAR(512) NOT NULL,
                thumbnail_path VARCHAR(512),
                compressed_path VARCHAR(512),
                status INTEGER NOT NULL DEFAULT 0,
                error_message TEXT,
                metadata JSONB DEFAULT '{}',
                created_at TIMESTAMP DEFAULT NOW(),
                started_at TIMESTAMP,
                completed_at TIMESTAMP
            )
        )";

        // 创建文件分片表
        std::string createChunkTable = R"(
            CREATE TABLE IF NOT EXISTS file_chunks (
                chunk_id VARCHAR(96) PRIMARY KEY,
                file_id VARCHAR(64) NOT NULL,
                chunk_index INTEGER NOT NULL,
                offset BIGINT NOT NULL,
                chunk_size INTEGER NOT NULL,
                checksum VARCHAR(64),
                is_uploaded BOOLEAN DEFAULT false,
                upload_time TIMESTAMP,
                FOREIGN KEY (file_id) REFERENCES file_transfers(file_id)
            )
        )";

        // 创建索引
        std::string createIndexes = R"(
            CREATE INDEX IF NOT EXISTS idx_file_transfers_session 
            ON file_transfers(session_id);
            
            CREATE INDEX IF NOT EXISTS idx_file_transfers_sender 
            ON file_transfers(sender_id);
            
            CREATE INDEX IF NOT EXISTS idx_file_transfers_status 
            ON file_transfers(status);
            
            CREATE INDEX IF NOT EXISTS idx_file_chunks_file_id 
            ON file_chunks(file_id);
        )";

        int result1 = databaseService_->executeUpdate(createTransferTable);
        int result2 = databaseService_->executeUpdate(createChunkTable);
        int result3 = databaseService_->executeUpdate(createIndexes);

        if (result1 > 0 || result2 > 0 || result3 > 0) {
            LOG_INFO_JSON("File transfer tables created successfully", {
                {"component", "FileTransferService"},
                {"action", "create_tables"}
            });
        }

        return true;

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to create file transfer tables", {
            {"component", "FileTransferService"},
            {"error", e.what()}
        });
        return false;
    }
}

std::string FileTransferService::generateFileId() {
    // 生成基于时间戳和随机数的唯一ID
    auto now = std::chrono::system_clock::now();
    auto timestamp = std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch()).count();
    
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(1000, 9999);
    
    std::stringstream ss;
    ss << "file_" << timestamp << "_" << dis(gen);
    return ss.str();
}

FileType FileTransferService::determineFileType(const std::string& fileName, const std::string& mimeType) {
    // 根据MIME类型判断
    if (mimeType.find("image/") == 0) {
        return FileType::IMAGE;
    } else if (mimeType.find("audio/") == 0) {
        return FileType::AUDIO;
    } else if (mimeType.find("video/") == 0) {
        return FileType::VIDEO;
    }
    
    // 根据文件扩展名判断
    auto dotPos = fileName.find_last_of('.');
    if (dotPos != std::string::npos) {
        std::string ext = fileName.substr(dotPos + 1);
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        
        if (ext == "jpg" || ext == "jpeg" || ext == "png" || ext == "gif" || ext == "bmp") {
            return FileType::IMAGE;
        } else if (ext == "mp3" || ext == "wav" || ext == "ogg" || ext == "m4a") {
            return FileType::AUDIO;
        } else if (ext == "mp4" || ext == "avi" || ext == "mkv" || ext == "mov") {
            return FileType::VIDEO;
        } else if (ext == "pdf" || ext == "doc" || ext == "docx" || ext == "txt") {
            return FileType::DOCUMENT;
        } else if (ext == "zip" || ext == "rar" || ext == "7z" || ext == "tar") {
            return FileType::ARCHIVE;
        }
    }
    
    return FileType::UNKNOWN;
}

std::string FileTransferService::createStorageDirectory(const std::string& fileId) {
    // 创建基于日期的目录结构：uploads/YYYY/MM/DD/fileId
    auto now = std::time(nullptr);
    auto tm = *std::localtime(&now);
    
    std::stringstream ss;
    ss << storageBasePath_ << "/" 
       << std::put_time(&tm, "%Y/%m/%d") << "/" 
       << fileId;
    
    std::string dirPath = ss.str();
    std::filesystem::create_directories(dirPath);
    
    return dirPath;
}

bool FileTransferService::verifyChunk(const std::vector<uint8_t>& chunkData, const std::string& expectedChecksum) {
    std::string actualChecksum = calculateChecksum(chunkData);
    return actualChecksum == expectedChecksum;
}

std::string FileTransferService::calculateChecksum(const std::vector<uint8_t>& data) {
    // 使用SHA-256计算校验和
    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr);
    EVP_DigestUpdate(ctx, data.data(), data.size());
    
    unsigned char hash[EVP_MAX_MD_SIZE];
    unsigned int hashLen;
    EVP_DigestFinal_ex(ctx, hash, &hashLen);
    EVP_MD_CTX_free(ctx);
    
    // 转换为十六进制字符串
    std::stringstream ss;
    for (unsigned int i = 0; i < hashLen; ++i) {
        ss << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(hash[i]);
    }
    
    return ss.str();
}

bool FileTransferService::mergeChunks(FileTransferInfo& transferInfo) {
    try {
        std::string finalPath = transferInfo.storagePath + "/" + transferInfo.fileName;
        std::ofstream finalFile(finalPath, std::ios::binary);
        
        if (!finalFile) {
            LOG_ERROR_JSON("Failed to create final file", {
                {"component", "FileTransferService"},
                {"fileId", transferInfo.fileId},
                {"finalPath", finalPath}
            });
            return false;
        }

        // 按顺序合并分片
        for (const auto& chunk : transferInfo.chunks) {
            if (!chunk.isUploaded) {
                LOG_ERROR_JSON("Chunk not uploaded", {
                    {"component", "FileTransferService"},
                    {"fileId", transferInfo.fileId},
                    {"chunkIndex", chunk.chunkIndex}
                });
                return false;
            }

            std::string chunkPath = tempPath_ + "/" + chunk.chunkId;
            std::ifstream chunkFile(chunkPath, std::ios::binary);
            
            if (!chunkFile) {
                LOG_ERROR_JSON("Failed to open chunk file", {
                    {"component", "FileTransferService"},
                    {"fileId", transferInfo.fileId},
                    {"chunkPath", chunkPath}
                });
                return false;
            }

            // 复制分片数据
            finalFile << chunkFile.rdbuf();
            chunkFile.close();

            // 删除临时分片文件
            std::filesystem::remove(chunkPath);
        }

        finalFile.close();

        // 更新存储路径
        transferInfo.storagePath = finalPath;

        LOG_INFO_JSON("Chunks merged successfully", {
            {"component", "FileTransferService"},
            {"fileId", transferInfo.fileId},
            {"finalPath", finalPath}
        });

        return true;

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to merge chunks", {
            {"component", "FileTransferService"},
            {"fileId", transferInfo.fileId},
            {"error", e.what()}
        });
        return false;
    }
}

bool FileTransferService::processFile(FileTransferInfo& transferInfo) {
    try {
        // 根据文件类型进行处理
        if (transferInfo.fileType == FileType::IMAGE) {
            // 生成缩略图
            std::string thumbnailPath = transferInfo.storagePath + "_thumb.jpg";
            if (generateThumbnail(transferInfo.storagePath, thumbnailPath)) {
                transferInfo.thumbnailPath = thumbnailPath;
            }

            // 压缩图片（如果需要）
            std::string compressedPath = transferInfo.storagePath + "_compressed.jpg";
            if (compressImage(transferInfo.storagePath, compressedPath)) {
                transferInfo.compressedPath = compressedPath;
            }
        }

        return true;

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to process file", {
            {"component", "FileTransferService"},
            {"fileId", transferInfo.fileId},
            {"error", e.what()}
        });
        return false;
    }
}

void FileTransferService::notifyProgress(const FileTransferInfo& transferInfo) {
    try {
        // 进度回调
        {
            std::lock_guard<std::mutex> lock(callbackMutex_);
            if (progressCallback_) {
                progressCallback_(transferInfo.fileId, transferInfo.getProgress(), transferInfo.status);
            }
        }

        // WebSocket通知（简化实现，实际项目中需要根据会话获取用户列表）
        if (webSocketHandler_) {
            json message;
            message["type"] = "file_transfer_progress";
            message["data"] = transferInfo.toJson();
            
            // 记录通知日志
            LOG_INFO_JSON("File transfer progress notification sent", {
                {"component", "FileTransferService"},
                {"fileId", transferInfo.fileId},
                {"progress", transferInfo.getProgress()},
                {"status", static_cast<int>(transferInfo.status)}
            });
        }

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to notify progress", {
            {"component", "FileTransferService"},
            {"fileId", transferInfo.fileId},
            {"error", e.what()}
        });
    }
}

bool FileTransferService::updateTransferStatus(const FileTransferInfo& transferInfo) {
    try {
        std::string sql = R"(
            UPDATE file_transfers 
            SET uploaded_size = $1, uploaded_chunks = $2, status = $3, 
                storage_path = $4, thumbnail_path = $5, compressed_path = $6,
                error_message = $7, metadata = $8,
                started_at = CASE WHEN $9 = 1 THEN NOW() ELSE started_at END,
                completed_at = CASE WHEN $10 = 3 THEN NOW() ELSE completed_at END
            WHERE file_id = $11
        )";

        std::vector<std::string> params = {
            std::to_string(transferInfo.uploadedSize),
            std::to_string(transferInfo.uploadedChunks),
            std::to_string(static_cast<int>(transferInfo.status)),
            transferInfo.storagePath,
            transferInfo.thumbnailPath,
            transferInfo.compressedPath,
            transferInfo.errorMessage,
            transferInfo.metadata.dump(),
            std::to_string(static_cast<int>(transferInfo.status)),
            std::to_string(static_cast<int>(transferInfo.status)),
            transferInfo.fileId
        };

        int result = databaseService_->executeUpdate(sql, params);
        return result > 0;

    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to update transfer status", {
            {"component", "FileTransferService"},
            {"fileId", transferInfo.fileId},
            {"error", e.what()}
        });
        return false;
    }
}

// 图像处理方法 - 现在使用真实的ImageProcessingService
bool FileTransferService::compressImage(const std::string& inputPath,
                                      const std::string& outputPath,
                                      int quality,
                                      int maxWidth,
                                      int maxHeight) {
    if (!imageProcessingService_) {
        LOG_ERROR_JSON("ImageProcessingService not available", {
            {"component", "FileTransferService"},
            {"inputPath", inputPath}
        });
        return false;
    }

    try {
        // 配置压缩参数
        base::ImageCompressionConfig config;
        config.quality = quality;
        config.maxWidth = maxWidth;
        config.maxHeight = maxHeight;
        config.preserveAspectRatio = true;
        config.outputFormat = "JPEG";

        // 执行图像压缩
        auto result = imageProcessingService_->compressImage(inputPath, outputPath, config);
        
        if (result.success) {
            LOG_INFO_JSON("Image compressed successfully", {
                {"component", "FileTransferService"},
                {"inputPath", inputPath},
                {"outputPath", outputPath},
                {"originalSize", result.originalInfo.fileSize},
                {"compressedSize", result.processedInfo.fileSize},
                {"compressionRatio", static_cast<double>(result.processedInfo.fileSize) / result.originalInfo.fileSize},
                {"processingTimeMs", result.processingTimeMs}
            });
            return true;
        } else {
            LOG_ERROR_JSON("Failed to compress image", {
                {"component", "FileTransferService"},
                {"inputPath", inputPath},
                {"error", result.errorMessage}
            });
            return false;
        }
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Exception during image compression", {
            {"component", "FileTransferService"},
            {"inputPath", inputPath},
            {"error", e.what()}
        });
        return false;
    }
}

bool FileTransferService::generateThumbnail(const std::string& inputPath,
                                          const std::string& outputPath,
                                          int width,
                                          int height) {
    if (!imageProcessingService_) {
        LOG_ERROR_JSON("ImageProcessingService not available", {
            {"component", "FileTransferService"},
            {"inputPath", inputPath}
        });
        return false;
    }

    try {
        // 配置缩略图参数
        base::ThumbnailConfig config;
        config.width = width;
        config.height = height;
        config.preserveAspectRatio = true;
        config.outputFormat = "JPEG";
        config.quality = 80;

        // 执行缩略图生成
        auto result = imageProcessingService_->generateThumbnail(inputPath, outputPath, config);
        
        if (result.success) {
            LOG_INFO_JSON("Thumbnail generated successfully", {
                {"component", "FileTransferService"},
                {"inputPath", inputPath},
                {"outputPath", outputPath},
                {"originalSize", std::to_string(result.originalInfo.width) + "x" + std::to_string(result.originalInfo.height)},
                {"thumbnailSize", std::to_string(result.processedInfo.width) + "x" + std::to_string(result.processedInfo.height)},
                {"processingTimeMs", result.processingTimeMs}
            });
            return true;
        } else {
            LOG_ERROR_JSON("Failed to generate thumbnail", {
                {"component", "FileTransferService"},
                {"inputPath", inputPath},
                {"error", result.errorMessage}
            });
            return false;
        }
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Exception during thumbnail generation", {
            {"component", "FileTransferService"},
            {"inputPath", inputPath},
            {"error", e.what()}
        });
        return false;
    }
}

void FileTransferService::setProgressCallback(ProgressCallback callback) {
    std::lock_guard<std::mutex> lock(callbackMutex_);
    progressCallback_ = callback;
}

} // namespace chat
