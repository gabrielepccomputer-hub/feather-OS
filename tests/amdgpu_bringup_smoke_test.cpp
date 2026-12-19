#include <feather/contiguous_page_allocator.hpp>
#include <cik_gfx_bringup.hpp>

#include <array>
#include <cstdint>

namespace {

constexpr std::uint64_t kPageSize = 4096;
constexpr std::uint32_t kMmioSize = 0x10000;

bool test_contiguous_page_allocations() {
    using feather::memory::u64;
    feather::memory::ContiguousPageRange range{
        0x10000000, 0x10000000 + 2 * kPageSize};
    u64 free_pages = 2;
    const u64 ring_address =
        feather::memory::allocate_contiguous_pages(&range, 1, 1, 0, &free_pages);
    const u64 fence_address =
        feather::memory::allocate_contiguous_pages(&range, 1, 1, 0, &free_pages);

    alignas(kPageSize) static std::array<std::uint32_t, kPageSize / 4>
        ring_memory{};
    alignas(kPageSize) static std::array<std::uint32_t, kPageSize / 4>
        fence_memory{};
    feather::amdgpu_r2::GfxRing ring{
        ring_memory.data(),
        ring_address,
        static_cast<std::uint32_t>(ring_memory.size()),
        0,
        fence_memory.data(),
        fence_address,
    };

    return ring_address != 0 && fence_address != 0 &&
           (ring_address & (kPageSize - 1)) == 0 &&
           (fence_address & (kPageSize - 1)) == 0 &&
           fence_address == ring_address + kPageSize && free_pages == 0 &&
           ring.valid();
}

bool test_tsc_calibration() {
    using feather::amdgpu_r2::calibrate_tsc_hz;
    std::uint64_t tsc_hz = 0;
    if (!calibrate_tsc_hz(10'000'000, 30'000'000, 10'000, &tsc_hz) ||
        tsc_hz != 2'000'000'000ull ||
        !feather::amdgpu_r2::wait_until([] { return true; }, 1, tsc_hz)) {
        return false;
    }
    return !calibrate_tsc_hz(10, 10, 1, &tsc_hz) &&
           !calibrate_tsc_hz(10, 20, 0, &tsc_hz) &&
           !calibrate_tsc_hz(10, 20, 1, nullptr);
}

bool test_read_only_mmio_probe() {
    using namespace feather::amdgpu_r2;
    alignas(4096) static std::array<std::uint32_t, kMmioSize / 4> registers{};
    registers[reg::GRBM_STATUS / 4] = 0x12345678;
    registers[reg::CP_ME_CNTL / 4] = reg::ME_HALT;
    registers[reg::CP_RB0_WPTR / 4] = 0xA5A5A5A5;
    registers[reg::CP_RB0_RPTR / 4] = 0x5A5A5A5A;
    const auto before = registers;

    MmioProbeResult result{};
    const MmioBar mmio{
        reinterpret_cast<volatile std::uint8_t*>(registers.data()),
        sizeof(registers),
    };
    if (probe_mmio_only(mmio, &result) != Status::Ok ||
        result.grbm_status != 0x12345678 ||
        result.cp_me_cntl != reg::ME_HALT) {
        return false;
    }
    return registers == before;
}

} // namespace

int main() {
    return test_contiguous_page_allocations() && test_tsc_calibration() &&
                   test_read_only_mmio_probe()
               ? 0
               : 1;
}
