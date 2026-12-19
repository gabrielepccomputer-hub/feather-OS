// SPDX-License-Identifier: MIT
#pragma once

namespace feather::amdgpu_r2 {

using u8 = unsigned char;
using u32 = unsigned int;
using u64 = unsigned long long;
using usize = unsigned long long;

enum class Status : u8 {
    Ok = 0,
    BadMmio,
    BadRing,
    FirmwareNotReady,
    BadTscFrequency,
    DeviceGone,
    CpHalted,
    RingFull,
    Timeout,
    FenceMismatch,
};

inline u64 rdtsc() noexcept {
#if defined(__x86_64__)
    u32 lo;
    u32 hi;
    asm volatile("lfence; rdtsc" : "=a"(lo), "=d"(hi) : : "memory");
    return (static_cast<u64>(hi) << 32) | lo;
#else
    return 0;
#endif
}

inline bool calibrate_tsc_hz(u64 start_tsc, u64 end_tsc, u64 elapsed_us,
                             u64* tsc_hz) noexcept {
    if (tsc_hz == nullptr || elapsed_us == 0 || end_tsc <= start_tsc) {
        return false;
    }
    const u64 cycles = end_tsc - start_tsc;
    if (cycles > (~u64{0}) / 1'000'000ull) {
        return false;
    }
    const u64 calibrated_hz =
        (cycles * 1'000'000ull) / elapsed_us;
    if (calibrated_hz == 0) {
        return false;
    }
    *tsc_hz = calibrated_hz;
    return true;
}

inline void cpu_relax() noexcept {
#if defined(__x86_64__)
    asm volatile("pause" ::: "memory");
#endif
}

template <typename Pred>
inline bool wait_until(Pred pred, u32 timeout_us, u64 tsc_hz) noexcept {
    if (tsc_hz < 1'000'000ull) {
        return false;
    }

    const u64 cycles_per_us = tsc_hz / 1'000'000ull;
    if (timeout_us != 0 &&
        cycles_per_us > (~u64{0}) / timeout_us) {
        return false;
    }
    const u64 budget = cycles_per_us * timeout_us;
    const u64 start = rdtsc();
    while (!pred()) {
        if (rdtsc() - start >= budget) {
            return pred();
        }
        cpu_relax();
    }
    return true;
}

inline void compiler_barrier() noexcept {
    asm volatile("" ::: "memory");
}

inline void full_fence() noexcept {
#if defined(__x86_64__)
    asm volatile("mfence" ::: "memory");
#endif
}

struct MmioBar {
    volatile std::uint8_t* base = nullptr;
    usize size_bytes = 0;

    [[nodiscard]] bool valid(usize off) const noexcept {
        return base != nullptr &&
               (reinterpret_cast<usize>(base) & 3u) == 0 &&
               (off & 3u) == 0 && size_bytes >= sizeof(std::uint32_t) &&
               off <= size_bytes - sizeof(std::uint32_t);
    }
};

inline u32 rreg32(const MmioBar& bar, usize off) noexcept {
    if (!bar.valid(off)) {
        return 0xFFFFFFFFu;
    }
    const auto value =
        *reinterpret_cast<volatile const u32*>(bar.base + off);
    compiler_barrier();
    return value;
}

inline bool wreg32(const MmioBar& bar, usize off, u32 value) noexcept {
    if (!bar.valid(off)) {
        return false;
    }
    compiler_barrier();
    *reinterpret_cast<volatile u32*>(bar.base + off) = value;
    compiler_barrier();
    return true;
}

inline bool wreg32_posted(const MmioBar& bar, usize off, u32 value) noexcept {
    return wreg32(bar, off, value) && rreg32(bar, off) != 0xFFFFFFFFu;
}

namespace reg {
// gfx_7_2_d.h values are register indices; Feather MMIO uses byte offsets.
inline constexpr usize GRBM_STATUS = 0x2004u * 4u;
inline constexpr usize CP_ME_CNTL = 0x21B6u * 4u;
inline constexpr usize CP_RB0_BASE = 0x3040u * 4u;
inline constexpr usize CP_RB0_CNTL = 0x3041u * 4u;
inline constexpr usize CP_RB0_RPTR_ADDR = 0x3043u * 4u;
inline constexpr usize CP_RB0_RPTR_ADDR_HI = 0x3044u * 4u;
inline constexpr usize CP_RB0_WPTR = 0x3045u * 4u;
inline constexpr usize CP_RB0_RPTR = 0x21C0u * 4u;

inline constexpr u32 CE_HALT = 0x01000000u;
inline constexpr u32 PFP_HALT = 0x04000000u;
inline constexpr u32 ME_HALT = 0x10000000u;
} // namespace reg

namespace pm4 {
inline constexpr u32 OP_NOP = 0x10u;
inline constexpr u32 OP_WRITE_DATA = 0x37u;
inline constexpr u32 DST_SEL_MEM_ASYNC = 5u << 8;
inline constexpr u32 WR_CONFIRM = 1u << 20;

constexpr u32 type3(u32 op, u32 body_dwords) noexcept {
    if (body_dwords == 0) {
        return 0;
    }
    return (3u << 30) | (((body_dwords - 1u) & 0x3FFFu) << 16) |
           ((op & 0xFFu) << 8);
}
} // namespace pm4

struct GfxRing {
    u32* cpu_ptr = nullptr;
    u64 gpu_addr = 0;
    u32 dword_count = 0;
    u32 wptr = 0;
    volatile u32* fence_cpu = nullptr;
    u64 fence_gpu = 0;

    [[nodiscard]] bool valid() const noexcept {
        return cpu_ptr != nullptr &&
               (reinterpret_cast<usize>(cpu_ptr) & 3u) == 0 &&
               dword_count >= 16 && dword_count <= (1u << 20) &&
               (dword_count & (dword_count - 1u)) == 0 &&
               wptr < dword_count && (gpu_addr & 3u) == 0 &&
               fence_cpu != nullptr &&
               (reinterpret_cast<usize>(fence_cpu) & 3u) == 0 &&
               (fence_gpu & 3u) == 0;
    }

    [[nodiscard]] u32 mask() const noexcept {
        return dword_count - 1u;
    }

    [[nodiscard]] bool has_space(u32 rptr, u32 required) const noexcept {
        if (rptr >= dword_count || required >= dword_count) {
            return false;
        }
        const u32 free_dwords = (rptr - wptr - 1u) & mask();
        return free_dwords >= required;
    }

    bool emit(u32 dword) noexcept {
        if (cpu_ptr == nullptr || wptr >= dword_count) {
            return false;
        }
        cpu_ptr[wptr] = dword;
        wptr = (wptr + 1u) & mask();
        return true;
    }

    bool emit_nop() noexcept {
        return emit(pm4::type3(pm4::OP_NOP, 1)) && emit(0);
    }

    bool emit_write_data(u64 addr, u32 value) noexcept {
        return emit(pm4::type3(pm4::OP_WRITE_DATA, 4)) &&
               emit(pm4::DST_SEL_MEM_ASYNC | pm4::WR_CONFIRM) &&
               emit(static_cast<u32>(addr & 0xFFFFFFFCu)) &&
               emit(static_cast<u32>(addr >> 32)) &&
               emit(value);
    }

    bool commit(const MmioBar& bar) noexcept {
        full_fence();
        return wreg32_posted(bar, reg::CP_RB0_WPTR, wptr);
    }

    [[nodiscard]] bool read_rptr(const MmioBar& bar, u32* rptr) const noexcept {
        if (rptr == nullptr) {
            return false;
        }
        const u32 raw = rreg32(bar, reg::CP_RB0_RPTR);
        if (raw == 0xFFFFFFFFu) {
            return false;
        }
        *rptr = raw & mask();
        return true;
    }
};

struct BringupConfig {
    MmioBar mmio{};
    GfxRing gfx_ring{};
    bool firmware_cik_validato = false;
    u32 timeout_us = 100'000;
    u64 tsc_hz = 0;
};

struct MmioProbeResult {
    u32 grbm_status;
    u32 cp_me_cntl;
};

inline Status probe_mmio_only(const MmioBar& mmio,
                              MmioProbeResult* result) noexcept {
    if (result == nullptr || !mmio.base ||
        !mmio.valid(reg::GRBM_STATUS) || !mmio.valid(reg::CP_ME_CNTL)) {
        return Status::BadMmio;
    }

    const u32 grbm_status = rreg32(mmio, reg::GRBM_STATUS);
    const u32 cp_me_cntl = rreg32(mmio, reg::CP_ME_CNTL);
    if (grbm_status == 0xFFFFFFFFu || cp_me_cntl == 0xFFFFFFFFu) {
        return Status::DeviceGone;
    }
    *result = {grbm_status, cp_me_cntl};
    return Status::Ok;
}

// Requires a CP already initialized with validated firmware, a configured
// ring, a working GART mapping, and a coherent fence address.
inline Status run_minimal_bringup(BringupConfig& cfg) noexcept {
    if (!cfg.mmio.base || cfg.mmio.size_bytes < 0x10000u ||
        !cfg.mmio.valid(reg::GRBM_STATUS) ||
        !cfg.mmio.valid(reg::CP_ME_CNTL) ||
        !cfg.mmio.valid(reg::CP_RB0_WPTR) ||
        !cfg.mmio.valid(reg::CP_RB0_RPTR)) {
        return Status::BadMmio;
    }
    if (!cfg.firmware_cik_validato) {
        return Status::FirmwareNotReady;
    }
    if (!cfg.gfx_ring.valid()) {
        return Status::BadRing;
    }
    if (cfg.tsc_hz < 1'000'000ull) {
        return Status::BadTscFrequency;
    }

    if (rreg32(cfg.mmio, reg::GRBM_STATUS) == 0xFFFFFFFFu) {
        return Status::DeviceGone;
    }
    const u32 me = rreg32(cfg.mmio, reg::CP_ME_CNTL);
    if (me == 0xFFFFFFFFu) {
        return Status::DeviceGone;
    }
    if ((me & (reg::ME_HALT | reg::PFP_HALT | reg::CE_HALT)) != 0) {
        return Status::CpHalted;
    }

    u32 rptr = 0;
    if (!cfg.gfx_ring.read_rptr(cfg.mmio, &rptr)) {
        return Status::DeviceGone;
    }
    constexpr std::uint32_t kCommandDwords = 7;
    if (!cfg.gfx_ring.has_space(rptr, kCommandDwords)) {
        return Status::RingFull;
    }

    constexpr std::uint32_t kMagic = 0xFEA74E12u;
    *cfg.gfx_ring.fence_cpu = 0;
    full_fence();
    if (!cfg.gfx_ring.emit_nop() ||
        !cfg.gfx_ring.emit_write_data(cfg.gfx_ring.fence_gpu, kMagic)) {
        return Status::BadRing;
    }
    if (!cfg.gfx_ring.commit(cfg.mmio)) {
        return Status::DeviceGone;
    }

    const u32 target = cfg.gfx_ring.wptr;
    if (!wait_until(
            [&] {
                u32 current_rptr = 0;
                return cfg.gfx_ring.read_rptr(cfg.mmio, &current_rptr) &&
                       current_rptr == target;
            },
            cfg.timeout_us, cfg.tsc_hz)) {
        return Status::Timeout;
    }

    const bool fenced = wait_until(
        [&] { return *cfg.gfx_ring.fence_cpu == kMagic; }, cfg.timeout_us,
        cfg.tsc_hz);
    return fenced ? Status::Ok : Status::FenceMismatch;
}

} // namespace feather::amdgpu_r2
