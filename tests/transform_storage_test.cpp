#include <algorithm>
#include <random>
#include <unordered_set>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "scene/transform_storage.h"

using namespace spark::scene;

TEST_CASE("Transform storage preserves live indices and resets reused slots", "[scene]")
{
    TransformStorage storage;
    const auto       a = storage.Allocate();
    CHECK(storage.IsAllocated(a));
    CHECK(storage.GetActiveCount() == 1);
    const auto b = storage.Allocate();
    const auto c = storage.Allocate();
    CHECK(a != b);
    CHECK(b != c);
    CHECK(a != c);
    storage.GetTransform(b).translation.x = 3;
    storage.GetWorldTransform(b)[3].x     = 4;
    storage.GetWorldTransform(c)[3].x     = 8;
    storage.Free(b);
    CHECK_FALSE(storage.IsAllocated(b));
    CHECK(storage.IsAllocated(c));
    CHECK(storage.GetWorldTransform(c)[3].x == 8);
    CHECK_FALSE(storage.IsAllocated(InvalidTransformIndex));
    CHECK_FALSE(storage.IsAllocated(3));
#ifndef _DEBUG
    storage.Free(b);
    CHECK(storage.GetActiveCount() == 2);
#endif
    const auto reused = storage.Allocate();
    CHECK(reused == b);
    CHECK(storage.GetSlotCount() == 3);
    CHECK(storage.GetTransform(reused).ToMatrix() == glm::mat4(1));
    CHECK(storage.GetWorldTransform(reused) == glm::mat4(1));

    std::vector<TransformIndex> grown;
    for(unsigned i = 0; i < 300; ++i)
        grown.push_back(storage.Allocate());
    CHECK(storage.GetWorldTransform(c)[3].x == 8);
    for(const auto index : grown)
        storage.Free(index);
    storage.Free(a);
    storage.Free(reused);
    storage.Free(c);
    CHECK(storage.GetActiveCount() == 0);
}

TEST_CASE("Transform slot counts agree with live indices during mixed operations", "[scene]")
{
    TransformStorage                   storage;
    std::unordered_set<TransformIndex> live;
    std::vector<TransformIndex>        insertionOrder;
    std::mt19937                       random(42);
    uint32_t                           highWater = 0;
    for(unsigned i = 0; i < 4000; ++i)
    {
        if(!insertionOrder.empty() && random() % 3 == 0)
        {
            const auto position      = random() % insertionOrder.size();
            const auto index         = insertionOrder[position];
            insertionOrder[position] = insertionOrder.back();
            insertionOrder.pop_back();
            storage.Free(index);
            CHECK(live.erase(index) == 1);
            CHECK_FALSE(storage.IsAllocated(index));
        }
        else
        {
            const auto index = storage.Allocate();
            CHECK(live.insert(index).second);
            CHECK(storage.IsAllocated(index));
            insertionOrder.push_back(index);
            highWater = std::max(highWater, static_cast<uint32_t>(live.size()));
        }
        CHECK(storage.GetActiveCount() == live.size());
        CHECK(storage.GetSlotCount() == highWater);
    }
    for(const auto index : live)
        storage.Free(index);
    CHECK(storage.GetActiveCount() == 0);
}
