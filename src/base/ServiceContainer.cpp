#include "ServiceContainer.h"
#include "Config.h"
#include "StructuredLogger.h"
#include <nlohmann/json.hpp>

namespace base {

void ServiceContainer::onConfigurationChanged(const ::Config& newConfig) {
    try {
        nlohmann::json logFields = {
            {"component", "ServiceContainer"},
            {"action", "configuration_changed"}
        };
        StructuredLogger::logWithFields(spdlog::level::info,
            "Processing configuration change notification", logFields);
        
        // 这里可以添加服务重新配置的逻辑
        // 例如：通知特定服务配置已更改，让它们重新初始化
        
        // 示例：如果将来有可配置的服务需要响应配置变更
        // 可以在此处添加相应的处理逻辑
        
        nlohmann::json successFields = {
            {"component", "ServiceContainer"},
            {"action", "configuration_processed"}
        };
        StructuredLogger::logWithFields(spdlog::level::debug,
            "Configuration change processed successfully", successFields);
            
    } catch (const std::exception& e) {
        nlohmann::json errorFields = {
            {"component", "ServiceContainer"},
            {"error_type", "config_change_processing_failed"},
            {"exception_message", e.what()}
        };
        StructuredLogger::logWithFields(spdlog::level::err,
            "Failed to process configuration change", errorFields);
    }
}

} // namespace base
