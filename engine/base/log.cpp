#include "log.h"

#include <algorithm>
#include <memory>
#include <mutex>

#if defined(SPARK_LOG_ANDROID)
#include <android/log.h>
#include <spdlog/sinks/sink.h>
#define SPARK_LOG_TAG "Spark"
#else
#include <spdlog/sinks/stdout_color_sinks.h>
#endif

namespace spark {
namespace {

std::mutex g_logSinkMutex;

#if defined(SPARK_LOG_ANDROID)
class AndroidLogSink final : public spdlog::sinks::sink
{
public:
    void log(const spdlog::details::log_msg& msg) override
    {
        const int priority = ToAndroidPriority(msg.level);
        const int size     = static_cast<int>(msg.payload.size());
        __android_log_print(priority, SPARK_LOG_TAG, "%.*s", size, msg.payload.data());
    }

    void flush() override {}

    void set_pattern(const std::string&) override {}
    void set_formatter(std::unique_ptr<spdlog::formatter>) override {}

private:
    static int ToAndroidPriority(spdlog::level::level_enum level)
    {
        switch(level)
        {
            case spdlog::level::trace:
                return ANDROID_LOG_VERBOSE;
            case spdlog::level::debug:
                return ANDROID_LOG_DEBUG;
            case spdlog::level::info:
                return ANDROID_LOG_INFO;
            case spdlog::level::warn:
                return ANDROID_LOG_WARN;
            case spdlog::level::err:
                return ANDROID_LOG_ERROR;
            case spdlog::level::critical:
                return ANDROID_LOG_FATAL;
            default:
                return ANDROID_LOG_DEFAULT;
        }
    }
};
#endif

}  // namespace

void InitializeLog()
{
    std::scoped_lock lock(g_logSinkMutex);
    spdlog::drop_all();

#if defined(SPARK_LOG_ANDROID)
    auto logger = std::make_shared<spdlog::logger>("spark", std::make_shared<AndroidLogSink>());
    spdlog::set_default_logger(logger);
    spdlog::set_pattern("%v");
#else
    auto logger = spdlog::stdout_color_mt("spark");
    spdlog::set_default_logger(logger);
    spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] %v");
#endif

    spdlog::set_level(spdlog::level::info);
}

void ShutdownLog()
{
    std::scoped_lock lock(g_logSinkMutex);
    spdlog::shutdown();
}

void AddLogSink(const spdlog::sink_ptr& sink)
{
    if(!sink)
        return;
    std::scoped_lock lock(g_logSinkMutex);
    auto             logger = spdlog::default_logger();
    if(!logger)
        return;
    auto& sinks = logger->sinks();
    if(std::find(sinks.begin(), sinks.end(), sink) == sinks.end())
        sinks.push_back(sink);
}

void RemoveLogSink(const spdlog::sink_ptr& sink)
{
    if(!sink)
        return;
    std::scoped_lock lock(g_logSinkMutex);
    auto             logger = spdlog::default_logger();
    if(!logger)
        return;
    auto& sinks = logger->sinks();
    sinks.erase(std::remove(sinks.begin(), sinks.end(), sink), sinks.end());
}

}  // namespace spark
