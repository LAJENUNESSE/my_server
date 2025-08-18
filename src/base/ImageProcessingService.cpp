#include "ImageProcessingService.h"
#include <spdlog/spdlog.h>
#include <fstream>
#include <filesystem>
#include <chrono>
#include <algorithm>
#include <cmath>

// STB库包含 - 仅在实现文件中定义
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image.h>
#include <stb_image_resize2.h>
#include <stb_image_write.h>

namespace base {

ImageProcessingService::ImageProcessingService() {
    spdlog::info("ImageProcessingService initialized with STB library support");
    spdlog::debug("Supported formats: JPEG, PNG, BMP, TGA, GIF (read-only)");
}

std::optional<ImageInfo> ImageProcessingService::getImageInfo(const std::string& imagePath) {
    if (!std::filesystem::exists(imagePath)) {
        spdlog::warn("Image file does not exist: {}", imagePath);
        return std::nullopt;
    }

    int width, height, channels;
    stbi_info(imagePath.c_str(), &width, &height, &channels);
    
    if (width == 0 || height == 0) {
        spdlog::error("Failed to get image info for: {}", imagePath);
        return std::nullopt;
    }

    ImageInfo info;
    info.width = width;
    info.height = height;
    info.channels = channels;
    info.aspectRatio = static_cast<double>(width) / height;
    info.format = detectImageFormat(nullptr, 0);  // 简化实现
    
    // 获取文件大小
    try {
        info.fileSize = std::filesystem::file_size(imagePath);
    } catch (const std::exception& e) {
        spdlog::warn("Failed to get file size for {}: {}", imagePath, e.what());
        info.fileSize = 0;
    }

    // 根据扩展名推测格式
    std::string ext = getFileExtension(imagePath);
    if (ext == "jpg" || ext == "jpeg") {
        info.format = "JPEG";
    } else if (ext == "png") {
        info.format = "PNG";
    } else if (ext == "bmp") {
        info.format = "BMP";
    } else if (ext == "tga") {
        info.format = "TGA";
    } else if (ext == "gif") {
        info.format = "GIF";
    } else {
        info.format = "UNKNOWN";
    }

    spdlog::debug("Image info for {}: {}x{}, {} channels, format: {}, size: {} bytes",
                  imagePath, width, height, channels, info.format, info.fileSize);

    return info;
}

ImageProcessingResult ImageProcessingService::compressImage(
    const std::string& inputPath,
    const std::string& outputPath,
    const ImageCompressionConfig& config) {
    
    auto start = std::chrono::steady_clock::now();
    ImageProcessingResult result;
    result.outputPath = outputPath;

    try {
        // 获取原始图像信息
        auto originalInfo = getImageInfo(inputPath);
        if (!originalInfo) {
            result.errorMessage = "Failed to read input image";
            return result;
        }
        result.originalInfo = *originalInfo;

        // 加载图像
        int width, height, channels;
        unsigned char* imageData = stbi_load(inputPath.c_str(), &width, &height, &channels, 0);
        if (!imageData) {
            result.errorMessage = "Failed to load image data";
            return result;
        }

        // 计算目标尺寸
        auto [targetWidth, targetHeight] = calculateTargetSize(
            width, height, config.maxWidth, config.maxHeight);

        std::vector<unsigned char> resizedData;
        
        // 如果需要调整大小
        if (targetWidth != width || targetHeight != height) {
            resizedData = resizeImage(imageData, width, height, channels, targetWidth, targetHeight);
            stbi_image_free(imageData);
            imageData = nullptr;
            
            if (resizedData.empty()) {
                result.errorMessage = "Failed to resize image";
                return result;
            }
        }

        // 创建输出目录
        std::filesystem::create_directories(std::filesystem::path(outputPath).parent_path());

        // 保存压缩后的图像
        bool saveSuccess = false;
        if (config.outputFormat == "JPEG" || getFileExtension(outputPath) == "jpg" || 
            getFileExtension(outputPath) == "jpeg") {
            const unsigned char* dataToSave = resizedData.empty() ? imageData : resizedData.data();
            saveSuccess = stbi_write_jpg(outputPath.c_str(), targetWidth, targetHeight, 
                                       channels, dataToSave, config.quality);
        } else if (config.outputFormat == "PNG" || getFileExtension(outputPath) == "png") {
            const unsigned char* dataToSave = resizedData.empty() ? imageData : resizedData.data();
            saveSuccess = stbi_write_png(outputPath.c_str(), targetWidth, targetHeight, 
                                       channels, dataToSave, targetWidth * channels);
        } else if (config.outputFormat == "BMP" || getFileExtension(outputPath) == "bmp") {
            const unsigned char* dataToSave = resizedData.empty() ? imageData : resizedData.data();
            saveSuccess = stbi_write_bmp(outputPath.c_str(), targetWidth, targetHeight, 
                                       channels, dataToSave);
        } else if (config.outputFormat == "TGA" || getFileExtension(outputPath) == "tga") {
            const unsigned char* dataToSave = resizedData.empty() ? imageData : resizedData.data();
            saveSuccess = stbi_write_tga(outputPath.c_str(), targetWidth, targetHeight, 
                                       channels, dataToSave);
        } else {
            // 默认使用JPEG
            const unsigned char* dataToSave = resizedData.empty() ? imageData : resizedData.data();
            saveSuccess = stbi_write_jpg(outputPath.c_str(), targetWidth, targetHeight, 
                                       channels, dataToSave, config.quality);
        }

        // 清理内存
        if (imageData) {
            stbi_image_free(imageData);
        }

        if (!saveSuccess) {
            result.errorMessage = "Failed to save compressed image";
            return result;
        }

        // 获取处理后的图像信息
        auto processedInfo = getImageInfo(outputPath);
        if (processedInfo) {
            result.processedInfo = *processedInfo;
        }

        // 计算处理时间
        auto end = std::chrono::steady_clock::now();
        result.processingTimeMs = std::chrono::duration<double, std::milli>(end - start).count();

        result.success = true;

        // 更新统计信息
        {
            std::lock_guard<std::mutex> lock(statsMutex_);
            processedImages_++;
            totalProcessingTimeMs_ += static_cast<size_t>(result.processingTimeMs);
            bytesProcessed_ += result.originalInfo.fileSize;
            if (result.processedInfo.fileSize < result.originalInfo.fileSize) {
                compressionSavings_ += (result.originalInfo.fileSize - result.processedInfo.fileSize);
            }
        }

        spdlog::info("Image compressed successfully: {} -> {} ({}x{} -> {}x{}, {:.1f}ms)",
                     inputPath, outputPath,
                     result.originalInfo.width, result.originalInfo.height,
                     result.processedInfo.width, result.processedInfo.height,
                     result.processingTimeMs);

    } catch (const std::exception& e) {
        result.errorMessage = "Exception during image compression: " + std::string(e.what());
        spdlog::error("Image compression failed for {}: {}", inputPath, e.what());
    }

    return result;
}

ImageProcessingResult ImageProcessingService::generateThumbnail(
    const std::string& inputPath,
    const std::string& outputPath,
    const ThumbnailConfig& config) {
    
    auto start = std::chrono::steady_clock::now();
    ImageProcessingResult result;
    result.outputPath = outputPath;

    try {
        // 获取原始图像信息
        auto originalInfo = getImageInfo(inputPath);
        if (!originalInfo) {
            result.errorMessage = "Failed to read input image";
            return result;
        }
        result.originalInfo = *originalInfo;

        // 加载图像
        int width, height, channels;
        unsigned char* imageData = stbi_load(inputPath.c_str(), &width, &height, &channels, 0);
        if (!imageData) {
            result.errorMessage = "Failed to load image data";
            return result;
        }

        // 计算缩略图尺寸
        int thumbWidth = config.width;
        int thumbHeight = config.height;
        
        if (config.preserveAspectRatio) {
            auto [targetWidth, targetHeight] = calculateTargetSize(
                width, height, config.width, config.height);
            thumbWidth = targetWidth;
            thumbHeight = targetHeight;
        }

        // 调整图像大小
        auto resizedData = resizeImage(imageData, width, height, channels, thumbWidth, thumbHeight);
        stbi_image_free(imageData);

        if (resizedData.empty()) {
            result.errorMessage = "Failed to resize image for thumbnail";
            return result;
        }

        // 创建输出目录
        std::filesystem::create_directories(std::filesystem::path(outputPath).parent_path());

        // 保存缩略图
        bool saveSuccess = false;
        if (config.outputFormat == "JPEG" || getFileExtension(outputPath) == "jpg" || 
            getFileExtension(outputPath) == "jpeg") {
            saveSuccess = stbi_write_jpg(outputPath.c_str(), thumbWidth, thumbHeight, 
                                       channels, resizedData.data(), config.quality);
        } else if (config.outputFormat == "PNG" || getFileExtension(outputPath) == "png") {
            saveSuccess = stbi_write_png(outputPath.c_str(), thumbWidth, thumbHeight, 
                                       channels, resizedData.data(), thumbWidth * channels);
        } else {
            // 默认使用JPEG
            saveSuccess = stbi_write_jpg(outputPath.c_str(), thumbWidth, thumbHeight, 
                                       channels, resizedData.data(), config.quality);
        }

        if (!saveSuccess) {
            result.errorMessage = "Failed to save thumbnail";
            return result;
        }

        // 获取处理后的图像信息
        auto processedInfo = getImageInfo(outputPath);
        if (processedInfo) {
            result.processedInfo = *processedInfo;
        }

        // 计算处理时间
        auto end = std::chrono::steady_clock::now();
        result.processingTimeMs = std::chrono::duration<double, std::milli>(end - start).count();

        result.success = true;

        // 更新统计信息
        {
            std::lock_guard<std::mutex> lock(statsMutex_);
            thumbnailsGenerated_++;
            totalProcessingTimeMs_ += static_cast<size_t>(result.processingTimeMs);
        }

        spdlog::info("Thumbnail generated successfully: {} -> {} ({}x{} -> {}x{}, {:.1f}ms)",
                     inputPath, outputPath,
                     result.originalInfo.width, result.originalInfo.height,
                     result.processedInfo.width, result.processedInfo.height,
                     result.processingTimeMs);

    } catch (const std::exception& e) {
        result.errorMessage = "Exception during thumbnail generation: " + std::string(e.what());
        spdlog::error("Thumbnail generation failed for {}: {}", inputPath, e.what());
    }

    return result;
}

std::vector<ImageProcessingResult> ImageProcessingService::generateThumbnailBatch(
    const std::vector<std::string>& inputPaths,
    const std::string& outputDir,
    const ThumbnailConfig& config) {
    
    std::vector<ImageProcessingResult> results;
    results.reserve(inputPaths.size());

    // 确保输出目录存在
    std::filesystem::create_directories(outputDir);

    for (const auto& inputPath : inputPaths) {
        std::string filename = std::filesystem::path(inputPath).stem().string();
        std::string extension = config.outputFormat == "PNG" ? ".png" : ".jpg";
        std::string outputPath = outputDir + "/" + filename + "_thumb" + extension;

        auto result = generateThumbnail(inputPath, outputPath, config);
        results.push_back(std::move(result));
    }

    spdlog::info("Batch thumbnail generation completed: {}/{} successful",
                 std::count_if(results.begin(), results.end(), 
                              [](const auto& r) { return r.success; }),
                 results.size());

    return results;
}

ImageProcessingResult ImageProcessingService::convertFormat(
    const std::string& inputPath,
    const std::string& outputPath,
    const std::string& targetFormat,
    int quality) {
    
    ImageCompressionConfig config;
    config.outputFormat = targetFormat;
    config.quality = quality;
    config.maxWidth = 0;  // 不调整尺寸
    config.maxHeight = 0;
    
    return compressImage(inputPath, outputPath, config);
}

ImageProcessingResult ImageProcessingService::optimizeForWeb(
    const std::string& inputPath,
    const std::string& outputPath,
    size_t maxFileSize) {
    
    // 先尝试标准压缩
    ImageCompressionConfig config;
    config.quality = 85;
    config.maxWidth = 1920;
    config.maxHeight = 1080;
    config.outputFormat = "JPEG";

    auto result = compressImage(inputPath, outputPath, config);
    
    if (!result.success) {
        return result;
    }

    // 如果指定了文件大小限制且超出，则进一步压缩
    if (maxFileSize > 0 && result.processedInfo.fileSize > maxFileSize) {
        spdlog::debug("File size {} exceeds limit {}, applying further compression",
                      result.processedInfo.fileSize, maxFileSize);

        // 降低质量并重新压缩
        for (int quality = 75; quality >= 50; quality -= 10) {
            config.quality = quality;
            auto retryResult = compressImage(inputPath, outputPath, config);
            
            if (retryResult.success && 
                (maxFileSize == 0 || retryResult.processedInfo.fileSize <= maxFileSize)) {
                spdlog::info("Web optimization successful with quality {}: {} bytes",
                             quality, retryResult.processedInfo.fileSize);
                return retryResult;
            }
        }
        
        spdlog::warn("Could not reduce file size below {} bytes, final size: {} bytes",
                     maxFileSize, result.processedInfo.fileSize);
    }

    return result;
}

bool ImageProcessingService::isSupportedFormat(const std::string& filepath) {
    std::string ext = getFileExtension(filepath);
    return ext == "jpg" || ext == "jpeg" || ext == "png" || 
           ext == "bmp" || ext == "tga" || ext == "gif";
}

std::vector<std::string> ImageProcessingService::getSupportedFormats() const {
    return {"JPEG", "PNG", "BMP", "TGA", "GIF"};
}

nlohmann::json ImageProcessingService::getServiceStats() const {
    std::lock_guard<std::mutex> lock(statsMutex_);
    
    nlohmann::json stats = {
        {"service_name", "ImageProcessingService"},
        {"images_processed", processedImages_},
        {"thumbnails_generated", thumbnailsGenerated_},
        {"total_processing_time_ms", totalProcessingTimeMs_},
        {"bytes_processed", bytesProcessed_},
        {"compression_savings_bytes", compressionSavings_},
        {"average_processing_time_ms", processedImages_ > 0 ? 
            static_cast<double>(totalProcessingTimeMs_) / processedImages_ : 0.0},
        {"supported_formats", getSupportedFormats()}
    };

    return stats;
}

// 私有方法实现

std::vector<unsigned char> ImageProcessingService::resizeImage(
    const unsigned char* imageData,
    int originalWidth, int originalHeight, int channels,
    int targetWidth, int targetHeight) {
    
    if (!imageData || targetWidth <= 0 || targetHeight <= 0) {
        return {};
    }

    std::vector<unsigned char> resizedData(targetWidth * targetHeight * channels);

    // 将通道数转换为stbir_pixel_layout枚举
    stbir_pixel_layout pixel_layout;
    switch (channels) {
        case 1: pixel_layout = STBIR_1CHANNEL; break;
        case 2: pixel_layout = STBIR_2CHANNEL; break;
        case 3: pixel_layout = STBIR_RGB; break;
        case 4: pixel_layout = STBIR_RGBA; break;
        default: 
            spdlog::error("Unsupported channel count: {}", channels);
            return {};
    }

    unsigned char* result = stbir_resize_uint8_linear(
        imageData, originalWidth, originalHeight, 0,
        resizedData.data(), targetWidth, targetHeight, 0,
        pixel_layout
    );

    if (result == NULL) {
        spdlog::error("Failed to resize image from {}x{} to {}x{}",
                      originalWidth, originalHeight, targetWidth, targetHeight);
        return {};
    }

    return resizedData;
}

std::pair<int, int> ImageProcessingService::calculateTargetSize(
    int originalWidth, int originalHeight,
    int maxWidth, int maxHeight) {
    
    if (maxWidth <= 0 && maxHeight <= 0) {
        return {originalWidth, originalHeight};
    }
    
    if (maxWidth <= 0) maxWidth = INT_MAX;
    if (maxHeight <= 0) maxHeight = INT_MAX;

    double aspectRatio = static_cast<double>(originalWidth) / originalHeight;
    
    int targetWidth = originalWidth;
    int targetHeight = originalHeight;

    // 如果超出最大尺寸，按宽高比缩放
    if (targetWidth > maxWidth) {
        targetWidth = maxWidth;
        targetHeight = static_cast<int>(targetWidth / aspectRatio);
    }

    if (targetHeight > maxHeight) {
        targetHeight = maxHeight;
        targetWidth = static_cast<int>(targetHeight * aspectRatio);
    }

    return {targetWidth, targetHeight};
}

std::string ImageProcessingService::getFileExtension(const std::string& filepath) {
    auto pos = filepath.find_last_of('.');
    if (pos == std::string::npos) {
        return "";
    }
    
    std::string ext = filepath.substr(pos + 1);
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    return ext;
}

std::string ImageProcessingService::detectImageFormat(const unsigned char* data, size_t size) {
    // 简化实现：基于文件扩展名
    // 实际项目中可以通过检查文件头来检测格式
    return "UNKNOWN";
}

} // namespace base
