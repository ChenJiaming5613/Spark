#pragma once

#include <atomic>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace spark {

class IRefCounted
{
protected:
    IRefCounted()          = default;
    virtual ~IRefCounted() = default;

public:
    virtual uint64_t AddRef()      = 0;
    virtual uint64_t Release()     = 0;
    virtual uint64_t GetRefCount() = 0;

    IRefCounted(const IRefCounted&)             = delete;
    IRefCounted(const IRefCounted&&)            = delete;
    IRefCounted& operator=(const IRefCounted&)  = delete;
    IRefCounted& operator=(const IRefCounted&&) = delete;
};

template <class T>
class RefCountPtr
{
public:
    using InterfaceType = T;

    template <bool Enabled, typename U = void>
    struct EnableIf
    {
    };

    template <typename U>
    struct EnableIf<true, U>
    {
        using Type = U;
    };

private:
    InterfaceType* m_ptr;

    template <class>
    friend class RefCountPtr;

    void InternalAddRef() const noexcept
    {
        if(m_ptr != nullptr)
        {
            m_ptr->AddRef();
        }
    }

    uint64_t InternalRelease() noexcept
    {
        uint64_t ref  = 0;
        T*       temp = m_ptr;

        if(temp != nullptr)
        {
            m_ptr = nullptr;
            ref   = temp->Release();
        }

        return ref;
    }

public:
    RefCountPtr() noexcept
        : m_ptr(nullptr)
    {
    }

    explicit RefCountPtr(std::nullptr_t) noexcept
        : m_ptr(nullptr)
    {
    }

    template <class U>
    explicit RefCountPtr(U* other) noexcept
        : m_ptr(other)
    {
        InternalAddRef();
    }

    RefCountPtr(const RefCountPtr& other) noexcept
        : m_ptr(other.m_ptr)
    {
        InternalAddRef();
    }

    // NVRHI-style derived-to-base handle conversion is intentional.
    template <class U>
    // NOLINTNEXTLINE(google-explicit-constructor)
    RefCountPtr(const RefCountPtr<U>& other, std::enable_if_t<std::is_convertible_v<U*, T*>, void*>* = nullptr) noexcept
        : m_ptr(other.m_ptr)
    {
        InternalAddRef();
    }

    RefCountPtr(RefCountPtr&& other) noexcept
        : m_ptr(nullptr)
    {
        if(this != reinterpret_cast<RefCountPtr*>(&reinterpret_cast<unsigned char&>(other)))
        {
            Swap(other);
        }
    }

    // NVRHI-style derived-to-base handle conversion is intentional.
    template <class U>
    // NOLINTNEXTLINE(google-explicit-constructor)
    RefCountPtr(RefCountPtr<U>&& other, std::enable_if_t<std::is_convertible_v<U*, T*>, void*>* = nullptr) noexcept
        : m_ptr(other.m_ptr)
    {
        other.m_ptr = nullptr;
    }

    ~RefCountPtr() noexcept { InternalRelease(); }

    RefCountPtr& operator=(std::nullptr_t) noexcept
    {
        InternalRelease();
        return *this;
    }

    RefCountPtr& operator=(T* other) noexcept
    {
        if(m_ptr != other)
        {
            RefCountPtr(other).Swap(*this);
        }
        return *this;
    }

    template <typename U>
    RefCountPtr& operator=(U* other) noexcept
    {
        RefCountPtr(other).Swap(*this);
        return *this;
    }

    RefCountPtr& operator=(const RefCountPtr& other) noexcept
    {
        if(m_ptr != other.m_ptr)
        {
            RefCountPtr(other).Swap(*this);
        }
        return *this;
    }

    template <class U>
    RefCountPtr& operator=(const RefCountPtr<U>& other) noexcept
    {
        RefCountPtr(other).Swap(*this);
        return *this;
    }

    RefCountPtr& operator=(RefCountPtr&& other) noexcept
    {
        RefCountPtr(static_cast<RefCountPtr&&>(other)).Swap(*this);
        return *this;
    }

    template <class U>
    RefCountPtr& operator=(RefCountPtr<U>&& other) noexcept
    {
        RefCountPtr(static_cast<RefCountPtr<U>&&>(other)).Swap(*this);
        return *this;
    }

    void Swap(RefCountPtr&& r) noexcept
    {
        T* tmp  = m_ptr;
        m_ptr   = r.m_ptr;
        r.m_ptr = tmp;
    }

    void Swap(RefCountPtr& r) noexcept
    {
        T* tmp  = m_ptr;
        m_ptr   = r.m_ptr;
        r.m_ptr = tmp;
    }

    [[nodiscard]] T* Get() const noexcept { return m_ptr; }

    // NVRHI-style implicit raw pointer access is intentional.
    // NOLINTNEXTLINE(google-explicit-constructor)
    operator T*() const { return m_ptr; }

    InterfaceType* operator->() const noexcept { return m_ptr; }

    T** operator&() { return ReleaseAndGetAddressOf(); }

    [[nodiscard]] T* const* GetAddressOf() const noexcept { return &m_ptr; }

    [[nodiscard]] T** GetAddressOf() noexcept { return &m_ptr; }

    [[nodiscard]] T** ReleaseAndGetAddressOf() noexcept
    {
        InternalRelease();
        return &m_ptr;
    }

    T* Detach() noexcept
    {
        T* ptr = m_ptr;
        m_ptr  = nullptr;
        return ptr;
    }

    // Set the pointer while keeping the object's reference count unchanged.
    void Attach(InterfaceType* other)
    {
        if(m_ptr != nullptr)
        {
            const auto ref = m_ptr->Release();
            assert(ref != 0 || m_ptr != other);
        }
        m_ptr = other;
    }

    // Create a wrapper around a raw object while keeping the object's reference count unchanged.
    static RefCountPtr<T> Create(T* other)
    {
        RefCountPtr<T> ptr;
        ptr.Attach(other);
        return ptr;
    }

    uint64_t Reset() { return InternalRelease(); }
};

using ResourceHandle = RefCountPtr<IRefCounted>;

template <class T>
class RefCounter : public T
{
private:
    std::atomic<uint64_t> m_refCount = 1;

public:
    uint64_t AddRef() override { return ++m_refCount; }

    uint64_t Release() override
    {
        const uint64_t result = --m_refCount;
        if(result == 0)
        {
            delete this;
        }
        return result;
    }

    uint64_t GetRefCount() override { return m_refCount.load(); }
};

}  // namespace spark
