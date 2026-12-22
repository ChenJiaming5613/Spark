/*
 * Minimal DDS texture loader for Spark.
 *
 * Structure and format decoding logic loosely based on NVIDIA Donut's DDSFile.cpp
 * (https://github.com/NVIDIA-RTX/Donut/blob/main/src/engine/DDSFile.cpp)
 * and Microsoft DirectXTK's DDSTextureLoader.cpp, both licensed under the MIT License.
 *
 * Copyright (c) 2014-2021, NVIDIA CORPORATION. All rights reserved.
 * Copyright (c) Microsoft Corporation. All rights reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 */

#include "dds_loader.h"

#include <cstring>

#include "base/log.h"

namespace spark::asset {
namespace {

constexpr uint32_t MakeFourCC(char c0, char c1, char c2, char c3)
{
    return static_cast<uint32_t>(static_cast<uint8_t>(c0)) | (static_cast<uint32_t>(static_cast<uint8_t>(c1)) << 8U)
           | (static_cast<uint32_t>(static_cast<uint8_t>(c2)) << 16U)
           | (static_cast<uint32_t>(static_cast<uint8_t>(c3)) << 24U);
}

constexpr uint32_t kDdsMagic = MakeFourCC('D', 'D', 'S', ' ');

constexpr uint32_t kDdsHeaderFlagsVolume  = 0x00800000U;
constexpr uint32_t kDdsCaps2Cubemap       = 0x00000200U;
constexpr uint32_t kDdsCaps2Volume        = 0x00200000U;
constexpr uint32_t kDdsPfAlphaPixels      = 0x00000001U;
constexpr uint32_t kDdsPfFourCC           = 0x00000004U;
constexpr uint32_t kDdsPfRgb              = 0x00000040U;
constexpr uint32_t kDdsPfRgba             = kDdsPfRgb | kDdsPfAlphaPixels;
constexpr uint32_t kDdsDimensionTexture2D = 3U;
constexpr uint32_t kDdsResourceMiscCube   = 0x4U;

constexpr uint32_t kDxgiFormatR8G8B8A8Unorm     = 28U;
constexpr uint32_t kDxgiFormatR8G8B8A8UnormSrgb = 29U;
constexpr uint32_t kDxgiFormatBC1Unorm          = 71U;
constexpr uint32_t kDxgiFormatBC1UnormSrgb      = 72U;
constexpr uint32_t kDxgiFormatBC3Unorm          = 77U;
constexpr uint32_t kDxgiFormatBC3UnormSrgb      = 78U;
constexpr uint32_t kDxgiFormatBC4Unorm          = 80U;
constexpr uint32_t kDxgiFormatBC5Unorm          = 83U;
constexpr uint32_t kDxgiFormatBC7Unorm          = 98U;
constexpr uint32_t kDxgiFormatBC7UnormSrgb      = 99U;

struct DDSPixelFormat
{
    uint32_t size;
    uint32_t flags;
    uint32_t fourCC;
    uint32_t rgbBitCount;
    uint32_t rBitMask;
    uint32_t gBitMask;
    uint32_t bBitMask;
    uint32_t aBitMask;
};
static_assert(sizeof(DDSPixelFormat) == 32);

struct DDSHeader
{
    uint32_t       size;
    uint32_t       flags;
    uint32_t       height;
    uint32_t       width;
    uint32_t       pitchOrLinearSize;
    uint32_t       depth;
    uint32_t       mipMapCount;
    uint32_t       reserved1[11];
    DDSPixelFormat ddspf;
    uint32_t       caps;
    uint32_t       caps2;
    uint32_t       caps3;
    uint32_t       caps4;
    uint32_t       reserved2;
};
static_assert(sizeof(DDSHeader) == 124);

struct DDSHeaderDXT10
{
    uint32_t dxgiFormat;
    uint32_t resourceDimension;
    uint32_t miscFlag;
    uint32_t arraySize;
    uint32_t miscFlags2;
};
static_assert(sizeof(DDSHeaderDXT10) == 20);

bool MapDxgiFormat(uint32_t dxgiFormat, scene::TextureFormat& outFormat)
{
    switch(dxgiFormat)
    {
        case kDxgiFormatR8G8B8A8Unorm:
        case kDxgiFormatR8G8B8A8UnormSrgb:
            outFormat = scene::TextureFormat::RGBA8;
            return true;
        case kDxgiFormatBC1Unorm:
        case kDxgiFormatBC1UnormSrgb:
            outFormat = scene::TextureFormat::BC1;
            return true;
        case kDxgiFormatBC3Unorm:
        case kDxgiFormatBC3UnormSrgb:
            outFormat = scene::TextureFormat::BC3;
            return true;
        case kDxgiFormatBC4Unorm:
            outFormat = scene::TextureFormat::BC4;
            return true;
        case kDxgiFormatBC5Unorm:
            outFormat = scene::TextureFormat::BC5;
            return true;
        case kDxgiFormatBC7Unorm:
        case kDxgiFormatBC7UnormSrgb:
            outFormat = scene::TextureFormat::BC7;
            return true;
        default:
            return false;
    }
}

bool MapLegacyPixelFormat(const DDSPixelFormat& pf, scene::TextureFormat& outFormat)
{
    if((pf.flags & kDdsPfFourCC) != 0U)
    {
        switch(pf.fourCC)
        {
            case MakeFourCC('D', 'X', 'T', '1'):
                outFormat = scene::TextureFormat::BC1;
                return true;
            case MakeFourCC('D', 'X', 'T', '5'):
                outFormat = scene::TextureFormat::BC3;
                return true;
            case MakeFourCC('A', 'T', 'I', '1'):
            case MakeFourCC('B', 'C', '4', 'U'):
                outFormat = scene::TextureFormat::BC4;
                return true;
            case MakeFourCC('A', 'T', 'I', '2'):
            case MakeFourCC('B', 'C', '5', 'U'):
                outFormat = scene::TextureFormat::BC5;
                return true;
            default:
                return false;
        }
    }

    if((pf.flags & kDdsPfRgba) == kDdsPfRgba && pf.rgbBitCount == 32U && pf.rBitMask == 0x000000FFU
       && pf.gBitMask == 0x0000FF00U && pf.bBitMask == 0x00FF0000U && pf.aBitMask == 0xFF000000U)
    {
        outFormat = scene::TextureFormat::RGBA8;
        return true;
    }

    return false;
}

}  // namespace

bool IsDDS(std::span<const uint8_t> bytes)
{
    if(bytes.size() < sizeof(uint32_t))
        return false;
    uint32_t magic = 0;
    std::memcpy(&magic, bytes.data(), sizeof(magic));
    return magic == kDdsMagic;
}

bool DecodeDDS(std::span<const uint8_t> bytes, scene::TextureData& out)
{
    if(!IsDDS(bytes) || bytes.size() < sizeof(uint32_t) + sizeof(DDSHeader))
        return false;

    DDSHeader header{};
    std::memcpy(&header, bytes.data() + sizeof(uint32_t), sizeof(header));
    if(header.size != sizeof(DDSHeader) || header.ddspf.size != sizeof(DDSPixelFormat))
    {
        SPARK_LOG_ERROR("DDS: invalid header size.");
        return false;
    }

    if(header.width == 0U || header.height == 0U)
    {
        SPARK_LOG_ERROR("DDS: zero texture dimensions.");
        return false;
    }

    if((header.flags & kDdsHeaderFlagsVolume) != 0U || (header.caps2 & kDdsCaps2Volume) != 0U || header.depth > 1U)
    {
        SPARK_LOG_ERROR("DDS: 3D/volume textures are not supported.");
        return false;
    }

    if((header.caps2 & kDdsCaps2Cubemap) != 0U)
    {
        SPARK_LOG_ERROR("DDS: cubemap textures are not supported.");
        return false;
    }

    size_t               dataOffset = sizeof(uint32_t) + sizeof(DDSHeader);
    scene::TextureFormat format     = scene::TextureFormat::RGBA8;

    const bool hasDx10Header = (header.ddspf.flags & kDdsPfFourCC) != 0U && header.ddspf.fourCC == MakeFourCC('D', 'X', '1', '0');
    if(hasDx10Header)
    {
        if(bytes.size() < dataOffset + sizeof(DDSHeaderDXT10))
        {
            SPARK_LOG_ERROR("DDS: truncated DX10 header.");
            return false;
        }
        DDSHeaderDXT10 dx10{};
        std::memcpy(&dx10, bytes.data() + dataOffset, sizeof(dx10));
        dataOffset += sizeof(DDSHeaderDXT10);

        if(dx10.resourceDimension != kDdsDimensionTexture2D || dx10.arraySize != 1U || (dx10.miscFlag & kDdsResourceMiscCube) != 0U)
        {
            SPARK_LOG_ERROR("DDS: only non-array 2D textures are supported.");
            return false;
        }
        if(!MapDxgiFormat(dx10.dxgiFormat, format))
        {
            SPARK_LOG_ERROR("DDS: unsupported DXGI format {}.", dx10.dxgiFormat);
            return false;
        }
    }
    else if(!MapLegacyPixelFormat(header.ddspf, format))
    {
        SPARK_LOG_ERROR("DDS: unsupported legacy pixel format (flags=0x{:x}, fourCC=0x{:x}).", header.ddspf.flags,
                        header.ddspf.fourCC);
        return false;
    }

    const uint32_t mipLevels = header.mipMapCount == 0U ? 1U : header.mipMapCount;
    const size_t   dataBytes = scene::CalcTextureTotalByteSize(header.width, header.height, mipLevels, format);
    if(dataBytes == 0U || bytes.size() - dataOffset < dataBytes)
    {
        SPARK_LOG_ERROR("DDS: invalid mip count ({}) or truncated payload for {}x{}.", mipLevels, header.width, header.height);
        return false;
    }

    out.width     = header.width;
    out.height    = header.height;
    out.mipLevels = mipLevels;
    out.format    = format;
    out.pixels.assign(bytes.data() + dataOffset, bytes.data() + dataOffset + dataBytes);
    return true;
}

}  // namespace spark::asset
