#pragma once

namespace feather::amdgpu {

using u32 = unsigned int;
using u64 = unsigned long long;
using usize = unsigned long long;

constexpr usize kCikGpuPageSize = 4096;
constexpr usize kCikFlatPageCount = 1u << 20;
constexpr u64 kCikPteFlagsSystemReadWrite = 0x67;
constexpr u32 kCikSdmaCopyPacketDwords = 7;
constexpr u32 kCikSdmaFillPacketDwords = 5;
constexpr u32 kCikSdmaFencePacketDwords = 4;
constexpr u32 kCikSdmaMaximumCopyBytes = 0x001fffff;

inline bool map_cik_system_page(u64* page_table, usize entry_count,
                                u64 gpu_address, u64 physical_address) {
    if (page_table == nullptr ||
        gpu_address >= (1ull << 32) ||
        physical_address >= (1ull << 48) ||
        (gpu_address & (kCikGpuPageSize - 1)) != 0 ||
        (physical_address & (kCikGpuPageSize - 1)) != 0) {
        return false;
    }

    const usize index = gpu_address / kCikGpuPageSize;
    if (index >= entry_count) {
        return false;
    }
    page_table[index] = physical_address | kCikPteFlagsSystemReadWrite;
    return true;
}

inline bool encode_cik_sdma_copy(u32* packet, usize capacity,
                                 u64 source, u64 destination, u32 byte_count) {
    if (packet == nullptr || capacity < kCikSdmaCopyPacketDwords ||
        byte_count == 0 || byte_count > kCikSdmaMaximumCopyBytes ||
        source > ~static_cast<u64>(0) - byte_count ||
        destination > ~static_cast<u64>(0) - byte_count) {
        return false;
    }

    packet[0] = 1u | (0u << 8);
    packet[1] = byte_count;
    packet[2] = 0;
    packet[3] = static_cast<u32>(source);
    packet[4] = static_cast<u32>(source >> 32);
    packet[5] = static_cast<u32>(destination);
    packet[6] = static_cast<u32>(destination >> 32);
    return true;
}

inline bool encode_cik_sdma_fence(u32* packet, usize capacity,
                                  u64 address, u32 sequence) {
    if (packet == nullptr || capacity < kCikSdmaFencePacketDwords ||
        address > ~static_cast<u64>(0) - sizeof(u32) ||
        (address & (sizeof(u32) - 1)) != 0) {
        return false;
    }

    packet[0] = 5u;
    packet[1] = static_cast<u32>(address);
    packet[2] = static_cast<u32>(address >> 32);
    packet[3] = sequence;
    return true;
}

inline bool encode_cik_sdma_fill(u32* packet, usize capacity,
                                 u64 destination, u32 value,
                                 u32 byte_count) {
    if (packet == nullptr || capacity < kCikSdmaFillPacketDwords ||
        byte_count == 0 || byte_count > kCikSdmaMaximumCopyBytes ||
        (byte_count & (sizeof(u32) - 1)) != 0 ||
        destination > ~static_cast<u64>(0) - byte_count ||
        (destination & (sizeof(u32) - 1)) != 0) {
        return false;
    }

    packet[0] = 11u;
    packet[1] = static_cast<u32>(destination);
    packet[2] = static_cast<u32>(destination >> 32);
    packet[3] = value;
    packet[4] = byte_count;
    return true;
}

} // namespace feather::amdgpu
