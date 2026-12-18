#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <volk.h>
#include "rhi/context.h"

namespace {

TEST_CASE("Context destructor handles uninitialized state", "[rhi][context]")
{
    spark::rhi::Context context;

    CHECK(context.GetInstance() == VK_NULL_HANDLE);
    CHECK(context.GetPhysicalDevice() == VK_NULL_HANDLE);
    CHECK(context.GetDevice() == VK_NULL_HANDLE);
}

TEST_CASE("Context initializes and destroys Vulkan instance", "[rhi][context]")
{
    spark::rhi::Context context;
    REQUIRE(context.InitInstance(nullptr, 0));

    VkInstance instance = context.GetInstance();
    REQUIRE(instance != VK_NULL_HANDLE);
    CHECK(context.GetPhysicalDevice() == VK_NULL_HANDLE);
    CHECK(context.GetDevice() == VK_NULL_HANDLE);

    REQUIRE(context.InitInstance(nullptr, 0));
    CHECK(context.GetInstance() != VK_NULL_HANDLE);
    CHECK(context.GetPhysicalDevice() == VK_NULL_HANDLE);
    CHECK(context.GetDevice() == VK_NULL_HANDLE);
}

TEST_CASE("Context initializes and destroys Vulkan device", "[rhi][context]")
{
    spark::rhi::ContextHandle context = spark::MakeHandle<spark::rhi::Context>();
    REQUIRE(context->InitInstance(nullptr, 0));
    REQUIRE(context->InitDevice(nullptr, 0, VK_NULL_HANDLE));

    constexpr std::size_t GraphicsQueueIndex = static_cast<std::size_t>(spark::rhi::QueueType::Graphics);
    CHECK(context->GetDevice() != VK_NULL_HANDLE);
    CHECK(context->GetPhysicalDevice() != VK_NULL_HANDLE);
    CHECK(context->GetQueueInfo().queues[GraphicsQueueIndex] != VK_NULL_HANDLE);
    CHECK(context->GetQueueInfo().queueFamilyIndices[GraphicsQueueIndex] != VK_QUEUE_FAMILY_IGNORED);

    REQUIRE(context->InitDevice(nullptr, 0, VK_NULL_HANDLE));
    CHECK(context->GetDevice() != VK_NULL_HANDLE);
    CHECK(context->GetQueueInfo().queues[GraphicsQueueIndex] != VK_NULL_HANDLE);

    REQUIRE(context->InitInstance(nullptr, 0));
    CHECK(context->GetDevice() == VK_NULL_HANDLE);

    context.Reset();
    CHECK(context.Get() == nullptr);
}

}  // namespace