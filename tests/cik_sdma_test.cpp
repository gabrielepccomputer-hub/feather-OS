#include <feather/cik_sdma.hpp>

#include <array>

int main() {
    std::array<feather::amdgpu::u64, 3> table{};
    constexpr feather::amdgpu::u64 gpu_page = 0x2000;
    constexpr feather::amdgpu::u64 physical_page = 0x1000;
    if (!feather::amdgpu::map_cik_system_page(
            table.data(), table.size(), gpu_page, physical_page) ||
        table[2] != (physical_page |
                     feather::amdgpu::kCikPteFlagsSystemReadWrite)) {
        return 1;
    }
    if (feather::amdgpu::map_cik_system_page(
            table.data(), table.size(), gpu_page + 1, physical_page) ||
        feather::amdgpu::map_cik_system_page(
            table.data(), 1, gpu_page, physical_page)) {
        return 1;
    }

    std::array<feather::amdgpu::u32,
               feather::amdgpu::kCikSdmaCopyPacketDwords> copy{};
    constexpr feather::amdgpu::u64 source = 0x1234567887654000ull;
    constexpr feather::amdgpu::u64 destination = 0x00000000fedcb000ull;
    if (!feather::amdgpu::encode_cik_sdma_copy(
            copy.data(), copy.size(), source, destination, 16) ||
        copy[0] != 1 || copy[1] != 16 || copy[2] != 0 ||
        copy[3] != 0x87654000u || copy[4] != 0x12345678u ||
        copy[5] != 0xfedcb000u || copy[6] != 0) {
        return 1;
    }
    if (feather::amdgpu::encode_cik_sdma_copy(
            copy.data(), copy.size(), source, destination, 0) ||
        feather::amdgpu::encode_cik_sdma_copy(
            copy.data(), 6, source, destination, 16) ||
        feather::amdgpu::encode_cik_sdma_copy(
            copy.data(), copy.size(), source, destination,
            feather::amdgpu::kCikSdmaMaximumCopyBytes + 1)) {
        return 1;
    }

    std::array<feather::amdgpu::u32,
               feather::amdgpu::kCikSdmaFillPacketDwords> fill{};
    if (!feather::amdgpu::encode_cik_sdma_fill(
            fill.data(), fill.size(), destination, 0xdeadbeefu, 16) ||
        fill[0] != 11 || fill[1] != 0xfedcb000u || fill[2] != 0 ||
        fill[3] != 0xdeadbeefu || fill[4] != 16 ||
        feather::amdgpu::encode_cik_sdma_fill(
            fill.data(), fill.size(), destination + 1, 0, 16) ||
        feather::amdgpu::encode_cik_sdma_fill(
            fill.data(), 4, destination, 0, 16) ||
        feather::amdgpu::encode_cik_sdma_fill(
            fill.data(), fill.size(), destination, 0, 3)) {
        return 1;
    }

    std::array<feather::amdgpu::u32,
               feather::amdgpu::kCikSdmaFencePacketDwords> fence{};
    if (!feather::amdgpu::encode_cik_sdma_fence(
            fence.data(), fence.size(), destination, 0xa5a55a5au) ||
        fence[0] != 5 || fence[1] != 0xfedcb000u ||
        fence[2] != 0 || fence[3] != 0xa5a55a5au ||
        feather::amdgpu::encode_cik_sdma_fence(
            fence.data(), fence.size(), destination + 1, 1)) {
        return 1;
    }
    return 0;
}
