#pragma once

#include <cstddef>
#include <cstdint>

namespace spark {

using Hash = uint64_t;

class Hasher
{
public:
    void U32(uint32_t value) { m_hash = (m_hash * 0x100000001b3ULL) ^ value; }

    void U64(uint64_t value)
    {
        U32(static_cast<uint32_t>(value & 0xffffffffU));
        U32(static_cast<uint32_t>(value >> 32));
    }

    template <typename T>
    void Data(const T* values, std::size_t count)
    {
        for(std::size_t i = 0; i < count; ++i)
            U64(static_cast<uint64_t>(values[i]));
    }

    Hash GetHash() const { return m_hash; }

private:
    Hash m_hash = 0xcbf29ce484222325ULL;
};

class HashedObject
{
public:
    explicit HashedObject(Hash hash)
        : m_hash(hash)
    {
    }

    Hash GetHash() const { return m_hash; }

protected:
    void SetHash(Hash hash) { m_hash = hash; }

private:
    Hash m_hash = 0;
};

}  // namespace spark
