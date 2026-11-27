#include <atomic>
#include <chrono>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "utils/intrusive.h"

namespace {

std::atomic<int>  g_destructions{0};
std::atomic<int>  g_customDeletions{0};
std::atomic<bool> g_valueMismatch{false};

void ResetCounters()
{
    g_destructions.store(0);
    g_customDeletions.store(0);
    g_valueMismatch.store(false);
}

class TrackedObject : public spark::IntrusivePtrEnabled<TrackedObject>
{
public:
    explicit TrackedObject(int value = 0)
        : value(value)
    {
    }

    ~TrackedObject() { g_destructions.fetch_add(1, std::memory_order_relaxed); }

    int value;
};

class ThreadedObject : public spark::IntrusivePtrEnabled<ThreadedObject, std::default_delete<ThreadedObject>, spark::MultiThreadCounter>
{
public:
    explicit ThreadedObject(int value = 0)
        : value(value)
    {
    }

    ~ThreadedObject() { g_destructions.fetch_add(1, std::memory_order_relaxed); }

    int value;
};

class CustomDeletedObject;

struct CustomDeleteCounter
{
    void operator()(CustomDeletedObject* object) const;
};

class CustomDeletedObject : public spark::IntrusivePtrEnabled<CustomDeletedObject, CustomDeleteCounter, spark::MultiThreadCounter>
{
public:
    ~CustomDeletedObject() { g_destructions.fetch_add(1, std::memory_order_relaxed); }
};

void CustomDeleteCounter::operator()(CustomDeletedObject* object) const
{
    g_customDeletions.fetch_add(1, std::memory_order_relaxed);
    delete object;
}

class SelfReferencingObject : public spark::IntrusivePtrEnabled<SelfReferencingObject>
{
public:
    spark::IntrusivePtr<SelfReferencingObject> GetSelfReference() { return ReferenceFromThis(); }

    ~SelfReferencingObject() { g_destructions.fetch_add(1, std::memory_order_relaxed); }
};

class BaseObject : public spark::IntrusivePtrEnabled<BaseObject, std::default_delete<BaseObject>, spark::MultiThreadCounter>
{
public:
    explicit BaseObject(int value)
        : m_value(value)
    {
    }

    virtual ~BaseObject() { g_destructions.fetch_add(1, std::memory_order_relaxed); }

    virtual int GetValue() const { return m_value; }

protected:
    int m_value;
};

class DerivedObject : public BaseObject
{
public:
    DerivedObject(int baseValue, int derivedValue)
        : BaseObject(baseValue)
        , m_derivedValue(derivedValue)
    {
    }

    int GetValue() const override { return m_value + m_derivedValue; }

private:
    int m_derivedValue;
};

TEST_CASE("P0-01 MakeHandle creates and releases a single reference", "[utils][intrusive]")
{
    ResetCounters();

    {
        auto handle = spark::MakeHandle<TrackedObject>(42);
        REQUIRE(static_cast<bool>(handle));
        REQUIRE(handle.Get() != nullptr);
        CHECK(handle->value == 42);
        CHECK((*handle).value == 42);
        CHECK(g_destructions.load() == 0);
    }

    CHECK(g_destructions.load() == 1);
}

TEST_CASE("P0-02 Copy construction and assignment share ownership", "[utils][intrusive]")
{
    ResetCounters();

    auto           first = spark::MakeHandle<TrackedObject>(1);
    TrackedObject* raw   = first.Get();

    {
        spark::IntrusivePtr<TrackedObject> copied(first);
        CHECK(copied == first);
        CHECK(copied.Get() == raw);
        CHECK(g_destructions.load() == 0);

        spark::IntrusivePtr<TrackedObject> assigned;
        assigned = first;
        CHECK(assigned == first);
        CHECK(assigned.Get() == raw);
        CHECK(g_destructions.load() == 0);
    }

    CHECK(g_destructions.load() == 0);
    CHECK(first.Get() == raw);

    first.Reset();
    CHECK(first.Get() == nullptr);
    CHECK(g_destructions.load() == 1);
}

TEST_CASE("P0-03 Self copy and move assignment preserve handle", "[utils][intrusive]")
{
    ResetCounters();

    {
        auto           handle = spark::MakeHandle<TrackedObject>(2);
        TrackedObject* raw    = handle.Get();

        handle = handle;
        CHECK(handle.Get() == raw);
        CHECK(g_destructions.load() == 0);

        handle = std::move(handle);
        CHECK(handle.Get() == raw);
        CHECK(g_destructions.load() == 0);
    }

    CHECK(g_destructions.load() == 1);
}

TEST_CASE("P0-04 Move construction and assignment transfer ownership", "[utils][intrusive]")
{
    ResetCounters();

    auto           source = spark::MakeHandle<TrackedObject>(3);
    TrackedObject* raw    = source.Get();

    auto moved = std::move(source);
    CHECK(!source);
    CHECK(source.Get() == nullptr);
    CHECK(moved.Get() == raw);
    CHECK(g_destructions.load() == 0);

    spark::IntrusivePtr<TrackedObject> target;
    target = std::move(moved);
    CHECK(!moved);
    CHECK(moved.Get() == nullptr);
    CHECK(target.Get() == raw);
    CHECK(g_destructions.load() == 0);

    target.Reset();
    CHECK(g_destructions.load() == 1);
}

TEST_CASE("P0-05 Reset is idempotent and empty handles are safe", "[utils][intrusive]")
{
    ResetCounters();

    spark::IntrusivePtr<TrackedObject> empty;
    CHECK(!empty);
    CHECK(empty.Get() == nullptr);
    empty.Reset();
    CHECK(g_destructions.load() == 0);

    auto handle = spark::MakeHandle<TrackedObject>(4);
    handle.Reset();
    CHECK(!handle);
    CHECK(g_destructions.load() == 1);

    handle.Reset();
    CHECK(!handle);
    CHECK(g_destructions.load() == 1);
}

TEST_CASE("P0-06 Release transfers raw pointer without decrementing", "[utils][intrusive]")
{
    ResetCounters();

    {
        auto           handle = spark::MakeHandle<TrackedObject>(5);
        TrackedObject* raw    = handle.Release();
        REQUIRE(raw != nullptr);
        CHECK(handle.Get() == nullptr);
        CHECK(!handle);
        CHECK(g_destructions.load() == 0);

        spark::IntrusivePtr<TrackedObject> reclaimed(raw);
        CHECK(reclaimed.Get() == raw);
        CHECK(g_destructions.load() == 0);
    }

    CHECK(g_destructions.load() == 1);

    ResetCounters();

    TrackedObject* rawFromTemporary = spark::MakeHandle<TrackedObject>(6).Release();
    REQUIRE(rawFromTemporary != nullptr);
    CHECK(g_destructions.load() == 0);
    delete rawFromTemporary;
    CHECK(g_destructions.load() == 1);
}

TEST_CASE("P0-07 Equality compares stored pointers", "[utils][intrusive]")
{
    ResetCounters();

    auto first  = spark::MakeHandle<TrackedObject>(7);
    auto second = spark::MakeHandle<TrackedObject>(7);
    auto same   = first;

    CHECK(first == same);
    CHECK_FALSE(first == second);
    CHECK(first != second);

    spark::IntrusivePtr<TrackedObject> emptyA;
    spark::IntrusivePtr<TrackedObject> emptyB;
    CHECK(emptyA == emptyB);
    CHECK(emptyA != first);
}

TEST_CASE("P0-08 ReferenceFromThis keeps object alive", "[utils][intrusive]")
{
    ResetCounters();

    {
        auto owner = spark::MakeHandle<SelfReferencingObject>();
        auto self  = owner->GetSelfReference();
        CHECK(self == owner);
        CHECK(g_destructions.load() == 0);

        owner.Reset();
        CHECK(g_destructions.load() == 0);
        CHECK(self->GetSelfReference().Get() != nullptr);
    }

    CHECK(g_destructions.load() == 1);
}

TEST_CASE("P0-09 nullptr constructs an empty handle and works as a return value", "[utils][intrusive]")
{
    ResetCounters();

    static_assert(std::is_constructible_v<spark::IntrusivePtr<TrackedObject>, std::nullptr_t>);

    spark::IntrusivePtr<TrackedObject> fromCopyInit = nullptr;
    spark::IntrusivePtr<TrackedObject> fromDirectInit(nullptr);
    CHECK_FALSE(fromCopyInit);
    CHECK(fromCopyInit.Get() == nullptr);
    CHECK_FALSE(fromDirectInit);
    CHECK(fromDirectInit.Get() == nullptr);
    CHECK(g_destructions.load() == 0);

    auto makeEmpty = []() -> spark::IntrusivePtr<TrackedObject> { return nullptr; };
    auto empty     = makeEmpty();
    CHECK_FALSE(empty);
    CHECK(empty.Get() == nullptr);
    const bool equalsNull = (empty == nullptr);
    CHECK(equalsNull);
    CHECK(g_destructions.load() == 0);
}

TEST_CASE("P0-10 nullptr assignment releases ownership and is idempotent", "[utils][intrusive]")
{
    ResetCounters();

    static_assert(std::is_assignable_v<spark::IntrusivePtr<TrackedObject>&, std::nullptr_t>);

    auto           handle = spark::MakeHandle<TrackedObject>(10);
    TrackedObject* raw    = handle.Get();
    auto           copy   = handle;

    handle = nullptr;
    CHECK_FALSE(handle);
    CHECK(handle.Get() == nullptr);
    CHECK(copy.Get() == raw);
    CHECK(g_destructions.load() == 0);

    copy = nullptr;
    CHECK_FALSE(copy);
    CHECK(g_destructions.load() == 1);

    copy = nullptr;
    CHECK_FALSE(copy);
    CHECK(g_destructions.load() == 1);
}

TEST_CASE("P0-11 nullptr handle works with custom deleter and threaded counter", "[utils][intrusive]")
{
    ResetCounters();

    spark::IntrusivePtr<CustomDeletedObject> custom = nullptr;
    CHECK_FALSE(custom);
    CHECK(custom.Get() == nullptr);

    custom = nullptr;
    CHECK_FALSE(custom);
    CHECK(g_customDeletions.load() == 0);
    CHECK(g_destructions.load() == 0);
}

TEST_CASE("P1-01 Single and multi thread counters delete at zero", "[utils][intrusive]")
{
    ResetCounters();

    {
        auto single     = spark::MakeHandle<TrackedObject>();
        auto multi      = spark::MakeHandle<ThreadedObject>();
        auto singleCopy = single;
        auto multiCopy  = multi;

        CHECK(g_destructions.load() == 0);

        single.Reset();
        multi.Reset();
        CHECK(g_destructions.load() == 0);

        singleCopy.Reset();
        CHECK(g_destructions.load() == 1);
        multiCopy.Reset();
        CHECK(g_destructions.load() == 2);
    }

    CHECK(g_destructions.load() == 2);
}

TEST_CASE("P1-02 Custom deleter invoked exactly once", "[utils][intrusive]")
{
    ResetCounters();

    {
        auto handle = spark::MakeHandle<CustomDeletedObject>();
        auto copy   = handle;

        handle.Reset();
        CHECK(g_customDeletions.load() == 0);
        CHECK(g_destructions.load() == 0);

        copy.Reset();
        CHECK(g_customDeletions.load() == 1);
        CHECK(g_destructions.load() == 1);
    }

    CHECK(g_customDeletions.load() == 1);
    CHECK(g_destructions.load() == 1);
}

TEST_CASE("P1-03 Upcast shares ownership and deletes via base", "[utils][intrusive]")
{
    ResetCounters();

    auto        derived = spark::MakeHandle<DerivedObject>(3, 4);
    BaseObject* rawBase = derived.Get();

    spark::IntrusivePtr<BaseObject> copiedBase(derived);
    CHECK(copiedBase.Get() == rawBase);
    CHECK(copiedBase->GetValue() == 7);
    CHECK(g_destructions.load() == 0);

    spark::IntrusivePtr<BaseObject> assignedBase;
    assignedBase = derived;
    CHECK(assignedBase.Get() == rawBase);
    CHECK(g_destructions.load() == 0);

    derived.Reset();
    CHECK(g_destructions.load() == 0);

    copiedBase.Reset();
    CHECK(g_destructions.load() == 0);

    assignedBase.Reset();
    CHECK(g_destructions.load() == 1);
}

TEST_CASE("P1-04 MakeDerivedHandle returns base intrusive pointer", "[utils][intrusive]")
{
    ResetCounters();

    auto handle = spark::MakeDerivedHandle<BaseObject, DerivedObject>(10, 20);
    static_assert(std::is_same_v<decltype(handle), spark::IntrusivePtr<BaseObject>>);

    REQUIRE(static_cast<bool>(handle));
    CHECK(handle->GetValue() == 30);
    CHECK(g_destructions.load() == 0);

    handle.Reset();
    CHECK(g_destructions.load() == 1);
}

TEST_CASE("P1-05 Const handles expose const access", "[utils][intrusive]")
{
    ResetCounters();

    auto        handle      = spark::MakeHandle<TrackedObject>(8);
    const auto& constHandle = handle;

    static_assert(std::is_same_v<decltype(constHandle.Get()), const TrackedObject*>);
    static_assert(std::is_same_v<decltype(*constHandle), const TrackedObject&>);
    static_assert(std::is_same_v<decltype(constHandle.operator->()), const TrackedObject*>);

    CHECK(constHandle.Get() == handle.Get());
    CHECK(constHandle->value == 8);
    CHECK((*constHandle).value == 8);
}

TEST_CASE("P1-06 MultiThreadCounter tolerates concurrent copies", "[utils][intrusive]")
{
    ResetCounters();

    constexpr int ThreadCount         = 4;
    constexpr int IterationsPerThread = 2000;

    auto                     owner = spark::MakeHandle<ThreadedObject>(9);
    std::vector<std::thread> threads;
    threads.reserve(ThreadCount);

    for(int i = 0; i < ThreadCount; ++i)
    {
        threads.emplace_back([owner]() {
            for(int j = 0; j < IterationsPerThread; ++j)
            {
                auto local = owner;
                if(local->value != 9)
                    g_valueMismatch.store(true, std::memory_order_relaxed);
            }
        });
    }

    for(auto& thread : threads)
        thread.join();

    CHECK(!g_valueMismatch.load());
    CHECK(g_destructions.load() == 0);

    owner.Reset();
    CHECK(g_destructions.load() == 1);
}

TEST_CASE("P2-01 Copy and reset throughput smoke test", "[utils][intrusive]")
{
    ResetCounters();

    constexpr int Iterations = 1000000;
    auto          handle     = spark::MakeHandle<ThreadedObject>();

    const auto start = std::chrono::steady_clock::now();
    for(int i = 0; i < Iterations; ++i)
    {
        spark::IntrusivePtr<ThreadedObject> copy = handle;
        copy.Reset();
    }
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);

    INFO("1,000,000 intrusive copy/reset pairs took " << elapsed.count() << " ms");
    CHECK(elapsed < std::chrono::seconds(5));
    CHECK(g_destructions.load() == 0);
}

}  // namespace
