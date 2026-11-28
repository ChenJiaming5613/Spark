#pragma once
#include <volk.h>
#include <utils/log.h>
#include <cstdlib>

#define VK_CHECK(expr)                                                                                                 \
    do                                                                                                                 \
    {                                                                                                                  \
        const VkResult vkCheckResult = (expr);                                                                         \
        if(vkCheckResult != VK_SUCCESS)                                                                                \
        {                                                                                                              \
            SPARK_LOG_ERROR("Vulkan error: {} failed with VkResult {} ({}:{})", #expr,                                 \
                            static_cast<int>(vkCheckResult), __FILE__, __LINE__);                                      \
            abort();                                                                                                   \
        }                                                                                                              \
    } while(0)
