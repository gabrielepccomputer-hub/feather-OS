# Feather AMDGPU port inventory

## Firmware-header first slice

`uefi_kernel.cpp` already owns firmware file I/O and keeps each loaded image
as a byte buffer plus its size. Keep that loader; pass a non-owning
`FirmwareBlobView` to the Feather adapter. Do not import Linux
`struct firmware`, firmware request/release, TTM, GEM, DCE, or AtomBIOS here.

The smallest useful subset of upstream `amdgpu_ucode.h` for the currently
bundled Mullins CIK images is:

- `common_firmware_header`: total/header sizes, header version, ucode version
  and size, payload offset, and CRC field.
- `gfx_firmware_header_v1_0`: PFP, ME, CE, and MEC images.
- `rlc_firmware_header_v1_0`: RLC image.
- `sdma_firmware_header_v1_0`: SDMA0 and SDMA1 images.

The corresponding Feather-side checks are:

- A bounds-safe equivalent of `amdgpu_ucode_validate()`; upstream only checks
  that `fw->size == hdr->size_bytes`, so Feather also checks the minimum
  header size and payload bounds before reading fields.
- The header-version comparison from `amdgpu_ucode_hdr_version()`.
- The existing little-endian readers and SDMA v1.0 parser in
  `kernel/include/feather/cik_firmware.hpp`.
- For GFX v1.0, bounds-check the jump-table range before any future consumer
  uses it. Header-printing functions are diagnostics and are not needed for
  validation.

The adapter deliberately does not implement Linux firmware request/release:
the existing UEFI loader remains the sole owner of file I/O and storage.
`crc32` is represented but not verified in this slice; upstream's basic
`amdgpu_ucode_validate()` does not verify it either.

Keep the AMD copyright and MIT permission notice with the adapted header
layouts. Do not copy the rest of `amdgpu_ucode.h`'s firmware-ID enum, union of
all ASIC generations, or TTM/GEM buffer-object declarations into this slice.

## First register-header step after firmware

For the first CIK SDMA register port, take only:

1. `cikd.h` for common CIK definitions.
2. `gca/gfx_7_2_d.h` for SDMA register offsets.
3. `gca/gfx_7_2_sh_mask.h` for SDMA register bit fields.

`gca/gfx_7_2_enum.h` will also be needed when porting SDMA packet/enumeration
logic, but is not a register header. `bif/bif_4_1_d.h` and
`bif/bif_4_1_sh_mask.h` are not required to validate firmware or upload SDMA
ucode; defer them until the GMC/BIF framebuffer-access path is in scope.

`cik_gfx_bringup.hpp` is a separate CP-ring probe scaffold. Its register
constants are byte offsets obtained by multiplying the GFX7 register indices
by four; the CP halt masks and PM4 WRITE_DATA fields were checked against
`gfx_7_2_sh_mask.h` and `cikd.h`. Do not call it until Feather has initialized
the CP, ring, GART mapping, and coherent fence buffer.
