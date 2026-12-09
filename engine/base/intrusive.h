#pragma once

#include <cstddef>
#include <cstdint>
#include <atomic>
#include <memory>

namespace spark {

class SingleThreadCounter
{
public:
    void AddRef() { m_count++; }

    bool ReleaseRef() { return --m_count == 0; }

private:
    uint32_t m_count = 1;
};

class MultiThreadCounter
{
public:
    MultiThreadCounter() { m_count.store(1, std::memory_order_relaxed); }

    void AddRef() { m_count.fetch_add(1, std::memory_order_relaxed); }

    bool ReleaseRef()
    {
        auto result = m_count.fetch_sub(1, std::memory_order_acq_rel);
        return result == 1;
    }

private:
    std::atomic_uint32_t m_count;
};

template <typename T>
class IntrusivePtr;

template <typename T, typename Deleter = std::default_delete<T>, typename RefCounter = SingleThreadCounter>
class IntrusivePtrEnabled
{
public:
    using IntrusivePtrType  = IntrusivePtr<T>;
    using EnabledBase       = T;
    using EnabledDeleter    = Deleter;
    using EnabledRefCounter = RefCounter;

    IntrusivePtrEnabled() = default;

    IntrusivePtrEnabled(const IntrusivePtrEnabled&) = delete;

    void operator=(const IntrusivePtrEnabled&) = delete;

    void AddRef() { m_refCounter.AddRef(); }

    void ReleaseRef()
    {
        if(m_refCounter.ReleaseRef())
        {
            Deleter()(static_cast<T*>(this));
        }
    }

protected:
    IntrusivePtr<T> ReferenceFromThis()
    {
        AddRef();
        return IntrusivePtr<T>(static_cast<T*>(this));
    }

private:
    RefCounter m_refCounter;
};

template <typename T>
class IntrusivePtr
{
public:
    template <typename U>
    friend class IntrusivePtr;

    IntrusivePtr() = default;

    IntrusivePtr(std::nullptr_t) noexcept {}

    explicit IntrusivePtr(T* handle)
        : m_data(handle)
    {
    }

    template <typename U>
    IntrusivePtr(const IntrusivePtr<U>& other)
    {
        *this = other;
    }

    IntrusivePtr(const IntrusivePtr& other) { *this = other; }

    template <typename U>
    IntrusivePtr(IntrusivePtr<U>&& other) noexcept
    {
        *this = std::move(other);
    }

    template <typename U>
    IntrusivePtr(IntrusivePtr&& other) noexcept
    {
        *this = std::move(other);
    }

    ~IntrusivePtr() { Reset(); }

    T& operator*() { return *m_data; }

    const T& operator*() const { return *m_data; }

    T* operator->() { return m_data; }

    const T* operator->() const { return m_data; }

    explicit operator bool() const { return m_data != nullptr; }

    bool operator==(const IntrusivePtr& other) const { return m_data == other.m_data; }

    bool operator!=(const IntrusivePtr& other) const { return m_data != other.m_data; }

    template <typename U>
    IntrusivePtr& operator=(const IntrusivePtr<U>& other)
    {
        static_assert(std::is_base_of_v<T, U>, "Cannot safely assign downcasted intrusive pointers.");

        using ReferenceBase =
            IntrusivePtrEnabled<typename T::EnabledBase, typename T::EnabledDeleter, typename T::EnabledRefCounter>;

        Reset();
        m_data = static_cast<T*>(other.m_data);

        // Static up-cast here to avoid potential issues with multiple intrusive inheritance.
        // Also makes sure that the pointer type actually inherits from this type.
        if(m_data)
            static_cast<ReferenceBase*>(m_data)->AddRef();
        return *this;
    }

    IntrusivePtr& operator=(const IntrusivePtr& other)
    {
        using ReferenceBase =
            IntrusivePtrEnabled<typename T::EnabledBase, typename T::EnabledDeleter, typename T::EnabledRefCounter>;

        if(this != &other)
        {
            Reset();
            m_data = other.m_data;
            if(m_data)
                static_cast<ReferenceBase*>(m_data)->AddRef();
        }
        return *this;
    }

    IntrusivePtr& operator=(std::nullptr_t)
    {
        Reset();
        return *this;
    }

    template <typename U>
    IntrusivePtr& operator=(IntrusivePtr<U>&& other) noexcept
    {
        Reset();
        m_data       = other.m_data;
        other.m_data = nullptr;
        return *this;
    }

    IntrusivePtr& operator=(IntrusivePtr&& other) noexcept
    {
        if(this != &other)
        {
            Reset();
            m_data       = other.m_data;
            other.m_data = nullptr;
        }
        return *this;
    }

    T* Get() { return m_data; }

    const T* Get() const { return m_data; }

    void Reset()
    {
        using ReferenceBase =
            IntrusivePtrEnabled<typename T::EnabledBase, typename T::EnabledDeleter, typename T::EnabledRefCounter>;

        // Static up-cast here to avoid potential issues with multiple intrusive inheritance.
        // Also makes sure that the pointer type actually inherits from this type.
        if(m_data)
            static_cast<ReferenceBase*>(m_data)->ReleaseRef();
        m_data = nullptr;
    }

    T* Release() &
    {
        T* ret = m_data;
        m_data = nullptr;
        return ret;
    }

    T* Release() &&
    {
        T* ret = m_data;
        m_data = nullptr;
        return ret;
    }

private:
    T* m_data = nullptr;
};

template <typename T, typename... P>
IntrusivePtr<T> MakeHandle(P&&... p)
{
    return IntrusivePtr<T>(new T(std::forward<P>(p)...));
}

template <typename Base, typename Derived, typename... P>
Base::IntrusivePtrType MakeDerivedHandle(P&&... p)
{
    return typename Base::IntrusivePtrType(new Derived(std::forward<P>(p)...));
}

}  // namespace spark