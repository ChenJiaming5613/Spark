#pragma once
#include <volk.h>
#include <cstdio>
#include <cstdlib>

#define VK_CHECK(expr)                                                                                                 \
    do                                                                                                                 \
    {                                                                                                                  \
        const VkResult vkCheckResult = (expr);                                                                         \
        if(vkCheckResult != VK_SUCCESS)                                                                                \
        {                                                                                                              \
            fprintf(stderr, "Vulkan error: %s failed with VkResult %d (%s:%d)\n", #expr,                               \
                    static_cast<int>(vkCheckResult), __FILE__, __LINE__);                                              \
            abort();                                                                                                   \
        }                                                                                                              \
    } while(0)
