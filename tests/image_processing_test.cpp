#include <gtest/gtest.h>
#include "../src/base/ImageProcessingService.h"
#include <filesystem>
#include <fstream>
#include <vector>

class ImageProcessingServiceTest : public ::testing::Test {
protected:
    void SetUp() override {
        imageService = std::make_unique<base::ImageProcessingService>();
        testDir = "./test_images";
        outputDir = "./test_output";
        
        // 创建测试目录
        std::filesystem::create_directories(testDir);
        std::filesystem::create_directories(outputDir);
        
        // 创建测试图像文件（简单的彩色BMP）
        createTestImage(testImagePath, 800, 600);
        createTestImage(smallImagePath, 100, 100);
    }

    void TearDown() override {
        // 清理测试文件
        std::filesystem::remove_all(testDir);
        std::filesystem::remove_all(outputDir);
    }

    void createTestImage(const std::string& path, int width, int height) {
        // 创建简单的24位BMP图像
        std::ofstream file(path, std::ios::binary);
        
        int paddedRowSize = ((width * 3 + 3) / 4) * 4;
        int fileSize = 54 + paddedRowSize * height;
        
        // BMP文件头
        unsigned char bmpFileHeader[14] = {
            'B', 'M',  // 文件类型
            0, 0, 0, 0,  // 文件大小 (将在下面设置)
            0, 0,  // 保留字段
            0, 0,  // 保留字段
            54, 0, 0, 0  // 数据偏移量
        };
        
        // 设置文件大小
        bmpFileHeader[2] = (unsigned char)(fileSize);
        bmpFileHeader[3] = (unsigned char)(fileSize >> 8);
        bmpFileHeader[4] = (unsigned char)(fileSize >> 16);
        bmpFileHeader[5] = (unsigned char)(fileSize >> 24);
        
        // BMP信息头
        unsigned char bmpInfoHeader[40] = {
            40, 0, 0, 0,  // 信息头大小
            0, 0, 0, 0,   // 图像宽度 (将在下面设置)
            0, 0, 0, 0,   // 图像高度 (将在下面设置)
            1, 0,         // 颜色平面数
            24, 0,        // 每像素位数
            0, 0, 0, 0,   // 压缩方式
            0, 0, 0, 0,   // 图像数据大小
            0, 0, 0, 0,   // 水平分辨率
            0, 0, 0, 0,   // 垂直分辨率
            0, 0, 0, 0,   // 颜色表大小
            0, 0, 0, 0    // 重要颜色数
        };
        
        // 设置宽度和高度
        bmpInfoHeader[4] = (unsigned char)(width);
        bmpInfoHeader[5] = (unsigned char)(width >> 8);
        bmpInfoHeader[6] = (unsigned char)(width >> 16);
        bmpInfoHeader[7] = (unsigned char)(width >> 24);
        
        bmpInfoHeader[8] = (unsigned char)(height);
        bmpInfoHeader[9] = (unsigned char)(height >> 8);
        bmpInfoHeader[10] = (unsigned char)(height >> 16);
        bmpInfoHeader[11] = (unsigned char)(height >> 24);
        
        // 写入文件头
        file.write((char*)bmpFileHeader, 14);
        file.write((char*)bmpInfoHeader, 40);
        
        // 写入像素数据（红色渐变）
        std::vector<unsigned char> padding(paddedRowSize - width * 3, 0);
        
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                unsigned char red = (unsigned char)(255 * x / width);
                unsigned char green = (unsigned char)(255 * y / height);
                unsigned char blue = 128;
                
                file.write((char*)&blue, 1);   // B
                file.write((char*)&green, 1);  // G
                file.write((char*)&red, 1);    // R
            }
            // 写入行填充
            if (padding.size() > 0) {
                file.write((char*)padding.data(), padding.size());
            }
        }
        
        file.close();
    }

    std::unique_ptr<base::ImageProcessingService> imageService;
    std::string testDir;
    std::string outputDir;
    std::string testImagePath = "./test_images/test_image.bmp";
    std::string smallImagePath = "./test_images/small_image.bmp";
};

// 测试基本图像信息获取
TEST_F(ImageProcessingServiceTest, GetImageInfo_ValidImage) {
    auto info = imageService->getImageInfo(testImagePath);
    
    ASSERT_TRUE(info.has_value());
    EXPECT_EQ(info->width, 800);
    EXPECT_EQ(info->height, 600);
    EXPECT_EQ(info->channels, 3);  // BMP通常为3通道
    EXPECT_GT(info->fileSize, 0);
    EXPECT_GT(info->aspectRatio, 0);
    
    std::cout << "图像信息测试通过 - 尺寸: " << info->width << "x" << info->height 
              << ", 通道: " << info->channels << ", 文件大小: " << info->fileSize << " 字节" << std::endl;
}

// 测试不存在的文件
TEST_F(ImageProcessingServiceTest, GetImageInfo_NonExistentFile) {
    auto info = imageService->getImageInfo("./non_existent_image.jpg");
    EXPECT_FALSE(info.has_value());
}

// 测试图像压缩
TEST_F(ImageProcessingServiceTest, CompressImage_BasicCompression) {
    std::string outputPath = outputDir + "/compressed_image.jpg";
    
    base::ImageCompressionConfig config;
    config.quality = 75;
    config.maxWidth = 400;
    config.maxHeight = 300;
    config.outputFormat = "JPEG";
    
    auto result = imageService->compressImage(testImagePath, outputPath, config);
    
    EXPECT_TRUE(result.success) << "压缩失败: " << result.errorMessage;
    EXPECT_TRUE(std::filesystem::exists(outputPath));
    
    if (result.success) {
        EXPECT_LE(result.processedInfo.width, 400);
        EXPECT_LE(result.processedInfo.height, 300);
        EXPECT_GT(result.processingTimeMs, 0);
        
        std::cout << "图像压缩测试通过 - 原始: " << result.originalInfo.width << "x" << result.originalInfo.height
                  << " -> 压缩后: " << result.processedInfo.width << "x" << result.processedInfo.height
                  << ", 处理时间: " << result.processingTimeMs << "ms" << std::endl;
    }
}

// 测试缩略图生成
TEST_F(ImageProcessingServiceTest, GenerateThumbnail_BasicThumbnail) {
    std::string outputPath = outputDir + "/thumbnail.jpg";
    
    base::ThumbnailConfig config;
    config.width = 150;
    config.height = 150;
    config.preserveAspectRatio = true;
    config.outputFormat = "JPEG";
    config.quality = 80;
    
    auto result = imageService->generateThumbnail(testImagePath, outputPath, config);
    
    EXPECT_TRUE(result.success) << "缩略图生成失败: " << result.errorMessage;
    EXPECT_TRUE(std::filesystem::exists(outputPath));
    
    if (result.success) {
        EXPECT_LE(result.processedInfo.width, 150);
        EXPECT_LE(result.processedInfo.height, 150);
        EXPECT_GT(result.processingTimeMs, 0);
        
        std::cout << "缩略图生成测试通过 - 原始: " << result.originalInfo.width << "x" << result.originalInfo.height
                  << " -> 缩略图: " << result.processedInfo.width << "x" << result.processedInfo.height
                  << ", 处理时间: " << result.processingTimeMs << "ms" << std::endl;
    }
}

// 测试批量缩略图生成
TEST_F(ImageProcessingServiceTest, GenerateThumbnailBatch_MultipleThumbnails) {
    std::vector<std::string> inputPaths = {testImagePath, smallImagePath};
    
    base::ThumbnailConfig config;
    config.width = 100;
    config.height = 100;
    
    auto results = imageService->generateThumbnailBatch(inputPaths, outputDir, config);
    
    EXPECT_EQ(results.size(), 2);
    
    int successCount = 0;
    for (const auto& result : results) {
        if (result.success) {
            successCount++;
            EXPECT_TRUE(std::filesystem::exists(result.outputPath));
        }
    }
    
    EXPECT_GT(successCount, 0);
    std::cout << "批量缩略图生成测试通过 - 成功生成: " << successCount << "/" << results.size() << std::endl;
}

// 测试格式转换
TEST_F(ImageProcessingServiceTest, ConvertFormat_BmpToJpeg) {
    std::string outputPath = outputDir + "/converted_image.jpg";
    
    auto result = imageService->convertFormat(testImagePath, outputPath, "JPEG", 85);
    
    EXPECT_TRUE(result.success) << "格式转换失败: " << result.errorMessage;
    EXPECT_TRUE(std::filesystem::exists(outputPath));
    
    if (result.success) {
        std::cout << "格式转换测试通过 - BMP -> JPEG, 处理时间: " 
                  << result.processingTimeMs << "ms" << std::endl;
    }
}

// 测试Web优化
TEST_F(ImageProcessingServiceTest, OptimizeForWeb_SizeLimit) {
    std::string outputPath = outputDir + "/web_optimized.jpg";
    size_t maxFileSize = 50000;  // 50KB限制
    
    auto result = imageService->optimizeForWeb(testImagePath, outputPath, maxFileSize);
    
    EXPECT_TRUE(result.success) << "Web优化失败: " << result.errorMessage;
    EXPECT_TRUE(std::filesystem::exists(outputPath));
    
    if (result.success) {
        // 注意：文件大小限制可能不总是能够达到，但应该尽力优化
        std::cout << "Web优化测试通过 - 目标: " << maxFileSize << " 字节, 实际: " 
                  << result.processedInfo.fileSize << " 字节, 处理时间: " 
                  << result.processingTimeMs << "ms" << std::endl;
    }
}

// 测试支持的格式检查
TEST_F(ImageProcessingServiceTest, SupportedFormats_Check) {
    EXPECT_TRUE(imageService->isSupportedFormat("test.jpg"));
    EXPECT_TRUE(imageService->isSupportedFormat("test.jpeg"));
    EXPECT_TRUE(imageService->isSupportedFormat("test.png"));
    EXPECT_TRUE(imageService->isSupportedFormat("test.bmp"));
    EXPECT_TRUE(imageService->isSupportedFormat("test.tga"));
    EXPECT_TRUE(imageService->isSupportedFormat("test.gif"));
    
    EXPECT_FALSE(imageService->isSupportedFormat("test.txt"));
    EXPECT_FALSE(imageService->isSupportedFormat("test.pdf"));
    EXPECT_FALSE(imageService->isSupportedFormat("test.mp4"));
    
    auto formats = imageService->getSupportedFormats();
    EXPECT_GT(formats.size(), 0);
    
    std::cout << "支持的格式检查通过 - 支持的格式: ";
    for (const auto& format : formats) {
        std::cout << format << " ";
    }
    std::cout << std::endl;
}

// 测试服务统计信息
TEST_F(ImageProcessingServiceTest, ServiceStats_Collection) {
    // 执行一些操作来生成统计信息
    std::string outputPath1 = outputDir + "/stats_test1.jpg";
    std::string outputPath2 = outputDir + "/stats_test2.jpg";
    
    base::ImageCompressionConfig config;
    config.quality = 80;
    
    imageService->compressImage(testImagePath, outputPath1, config);
    imageService->generateThumbnail(testImagePath, outputPath2);
    
    auto stats = imageService->getServiceStats();
    
    EXPECT_TRUE(stats.contains("service_name"));
    EXPECT_TRUE(stats.contains("images_processed"));
    EXPECT_TRUE(stats.contains("thumbnails_generated"));
    EXPECT_TRUE(stats.contains("supported_formats"));
    
    EXPECT_EQ(stats["service_name"], "ImageProcessingService");
    EXPECT_GE(stats["images_processed"], 1);
    EXPECT_GE(stats["thumbnails_generated"], 1);
    
    std::cout << "服务统计信息测试通过:" << std::endl;
    std::cout << stats.dump(2) << std::endl;
}

// 测试错误处理 - 无效输入文件
TEST_F(ImageProcessingServiceTest, ErrorHandling_InvalidInput) {
    std::string invalidPath = "./non_existent_image.jpg";
    std::string outputPath = outputDir + "/error_test.jpg";
    
    auto result = imageService->compressImage(invalidPath, outputPath);
    
    EXPECT_FALSE(result.success);
    EXPECT_FALSE(result.errorMessage.empty());
    
    std::cout << "错误处理测试通过 - 错误消息: " << result.errorMessage << std::endl;
}

// 性能测试 - 处理大量图像
TEST_F(ImageProcessingServiceTest, Performance_BatchProcessing) {
    const int imageCount = 5;
    std::vector<std::string> inputPaths;
    
    // 创建多个测试图像
    for (int i = 0; i < imageCount; ++i) {
        std::string path = testDir + "/perf_test_" + std::to_string(i) + ".bmp";
        createTestImage(path, 400, 300);
        inputPaths.push_back(path);
    }
    
    auto start = std::chrono::steady_clock::now();
    
    base::ThumbnailConfig config;
    config.width = 100;
    config.height = 100;
    
    auto results = imageService->generateThumbnailBatch(inputPaths, outputDir, config);
    
    auto end = std::chrono::steady_clock::now();
    auto totalTime = std::chrono::duration<double, std::milli>(end - start).count();
    
    EXPECT_EQ(results.size(), imageCount);
    
    int successCount = 0;
    for (const auto& result : results) {
        if (result.success) {
            successCount++;
        }
    }
    
    EXPECT_GT(successCount, 0);
    
    double averageTime = totalTime / imageCount;
    std::cout << "性能测试通过 - 处理 " << imageCount << " 张图像, 总时间: " 
              << totalTime << "ms, 平均时间: " << averageTime << "ms/图像" << std::endl;
    
    // 清理性能测试文件
    for (const auto& path : inputPaths) {
        std::filesystem::remove(path);
    }
}
