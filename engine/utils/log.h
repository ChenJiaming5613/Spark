#pragma once

#include <spdlog/spdlog.h>

namespace spark {

void InitializeLog();
void ShutdownLog();

}  // namespace spark

#define SPARK_LOG_TRACE(...) SPDLOG_TRACE(__VA_ARGS__)
#define SPARK_LOG_DEBUG(...) SPDLOG_DEBUG(__VA_ARGS__)
#define SPARK_LOG_INFO(...) SPDLOG_INFO(__VA_ARGS__)
#define SPARK_LOG_WARN(...) SPDLOG_WARN(__VA_ARGS__)
#define SPARK_LOG_ERROR(...) SPDLOG_ERROR(__VA_ARGS__)
#define SPARK_LOG_CRITICAL(...) SPDLOG_CRITICAL(__VA_ARGS__)

#ifdef _DEBUG
#define SPARK_ASSERT(x)                                                                                                \
    do                                                                                                                 \
    {                                                                                                                  \
        if(!bool(x))                                                                                                   \
        {                                                                                                              \
            SPARK_LOG_CRITICAL("Error at %s:%d.\n", __FILE__, __LINE__);                                               \
            abort();                                                                                                   \
        }                                                                                                              \
    } while(0)
#else
#define SPARK_ASSERT(x) ((void)0)
#endif