/*
 * Copyright 2014 Advanced Micro Devices, Inc.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
 * THE COPYRIGHT HOLDER(S) OR AUTHOR(S) BE LIABLE FOR ANY CLAIM, DAMAGES OR
 * OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE,
 * ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR
 * OTHER DEALINGS IN THE SOFTWARE.
 */

#pragma once

#include <feather/cik_firmware.hpp>

namespace feather::amdgpu {

struct FirmwareBlobView {
    const u8* data;
    usize size;
};

struct CommonFirmwareHeader {
    u32 size_bytes;
    u32 header_size_bytes;
    u16 header_version_major;
    u16 header_version_minor;
    u16 ip_version_major;
    u16 ip_version_minor;
    u32 ucode_version;
    u32 ucode_size_bytes;
    u32 ucode_array_offset_bytes;
    u32 crc32;
};

struct GfxFirmwareHeaderV1 {
    CommonFirmwareHeader header;
    u32 ucode_feature_version;
    u32 jt_offset;
    u32 jt_size;
};

struct RlcFirmwareHeaderV1 {
    CommonFirmwareHeader header;
    u32 ucode_feature_version;
    u32 save_and_restore_offset;
    u32 clear_state_descriptor_offset;
    u32 avail_scratch_ram_locations;
    u32 master_pkt_description_offset;
};

struct SdmaFirmwareHeaderV1 {
    CommonFirmwareHeader header;
    u32 ucode_feature_version;
    u32 ucode_change_version;
    u32 jt_offset;
    u32 jt_size;
};

static_assert(sizeof(CommonFirmwareHeader) == 32);
static_assert(sizeof(GfxFirmwareHeaderV1) == 44);
static_assert(sizeof(RlcFirmwareHeaderV1) == 52);
static_assert(sizeof(SdmaFirmwareHeaderV1) == 48);

enum class CikFirmwareKind {
    gfx_v1,
    rlc_v1,
    sdma_v1,
};

struct CommonFirmwareInfo {
    u32 header_size_bytes;
    u32 ucode_version;
    u32 ucode_size_bytes;
    u32 ucode_array_offset_bytes;
    u32 crc32;
};

inline bool validate_cik_firmware_blob(FirmwareBlobView blob,
                                       CikFirmwareKind kind,
                                       CommonFirmwareInfo* info) {
    if (blob.data == nullptr || info == nullptr ||
        blob.size < sizeof(CommonFirmwareHeader)) {
        return false;
    }

    usize required_header_size = sizeof(CommonFirmwareHeader);
    switch (kind) {
    case CikFirmwareKind::gfx_v1:
        required_header_size = sizeof(GfxFirmwareHeaderV1);
        break;
    case CikFirmwareKind::rlc_v1:
        required_header_size = sizeof(RlcFirmwareHeaderV1);
        break;
    case CikFirmwareKind::sdma_v1:
        required_header_size = sizeof(SdmaFirmwareHeaderV1);
        break;
    default:
        return false;
    }

    const u32 file_size = read_u32_le(blob.data);
    const u32 header_size = read_u32_le(blob.data + 4);
    const u16 header_major = read_u16_le(blob.data + 8);
    const u16 header_minor = read_u16_le(blob.data + 10);
    const u32 ucode_version = read_u32_le(blob.data + 16);
    const u32 ucode_size = read_u32_le(blob.data + 20);
    const u32 ucode_offset = read_u32_le(blob.data + 24);

    if (file_size != blob.size || header_size < required_header_size ||
        header_size > blob.size || header_major != 1 || header_minor != 0 ||
        ucode_version == 0 || ucode_size == 0 ||
        ucode_offset < header_size || ucode_offset > blob.size ||
        ucode_size > blob.size - ucode_offset) {
        return false;
    }

    if (kind == CikFirmwareKind::gfx_v1) {
        const u32 jt_offset = read_u32_le(blob.data + 36);
        const u32 jt_size = read_u32_le(blob.data + 40);
        const u32 payload_dwords = ucode_size / sizeof(u32);
        if (jt_size != 0 &&
            (jt_offset > payload_dwords ||
             jt_size > payload_dwords - jt_offset)) {
            return false;
        }
    }

    *info = {header_size, ucode_version, ucode_size, ucode_offset,
             read_u32_le(blob.data + 28)};
    return true;
}

} // namespace feather::amdgpu
