#pragma once

namespace feather::amdgpu {

using u8 = unsigned char;
using u16 = unsigned short;
using u32 = unsigned int;
using usize = unsigned long long;

struct SdmaFirmwareInfo {
    u32 version;
    u32 feature_version;
    u32 payload_offset;
    u32 payload_size;
};

inline u16 read_u16_le(const u8* bytes) {
    return static_cast<u16>(bytes[0]) |
           static_cast<u16>(static_cast<u16>(bytes[1]) << 8);
}

inline u32 read_u32_le(const u8* bytes) {
    return static_cast<u32>(bytes[0]) |
           (static_cast<u32>(bytes[1]) << 8) |
           (static_cast<u32>(bytes[2]) << 16) |
           (static_cast<u32>(bytes[3]) << 24);
}

inline bool parse_sdma_firmware(const u8* bytes, usize size,
                               SdmaFirmwareInfo* info) {
    constexpr usize kSdmaHeaderSize = 48;
    if (bytes == nullptr || info == nullptr || size < kSdmaHeaderSize ||
        read_u32_le(bytes) != size ||
        read_u16_le(bytes + 8) != 1 ||
        read_u16_le(bytes + 10) != 0) {
        return false;
    }

    const u32 header_size = read_u32_le(bytes + 4);
    const u32 payload_size = read_u32_le(bytes + 20);
    const u32 payload_offset = read_u32_le(bytes + 24);
    if (header_size < kSdmaHeaderSize || header_size > size ||
        payload_size == 0 || (payload_size & 3u) != 0 ||
        payload_offset < header_size || payload_offset > size ||
        payload_size > size - payload_offset) {
        return false;
    }

    info->version = read_u32_le(bytes + 16);
    info->feature_version = read_u32_le(bytes + 32);
    info->payload_offset = payload_offset;
    info->payload_size = payload_size;
    return info->version != 0;
}

} // namespace feather::amdgpu
