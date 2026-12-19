#include <feather/cik_firmware.hpp>

#include <fstream>
#include <iterator>
#include <vector>

int main(int argc, char** argv) {
    if (argc != 2) {
        return 1;
    }

    std::ifstream input(argv[1], std::ios::binary);
    if (!input) {
        return 1;
    }
    const std::vector<feather::amdgpu::u8> firmware(
        std::istreambuf_iterator<char>(input), {});
    feather::amdgpu::SdmaFirmwareInfo info{};
    if (!feather::amdgpu::parse_sdma_firmware(
            firmware.data(), firmware.size(), &info) ||
        info.payload_offset + info.payload_size != firmware.size()) {
        return 1;
    }

    std::vector<feather::amdgpu::u8> invalid = firmware;
    invalid[0] ^= 1;
    if (feather::amdgpu::parse_sdma_firmware(
            invalid.data(), invalid.size(), &info)) {
        return 1;
    }

    invalid = firmware;
    invalid[24] = 0xff;
    invalid[25] = 0xff;
    invalid[26] = 0xff;
    invalid[27] = 0x7f;
    return feather::amdgpu::parse_sdma_firmware(
               invalid.data(), invalid.size(), &info)
               ? 1
               : 0;
}
