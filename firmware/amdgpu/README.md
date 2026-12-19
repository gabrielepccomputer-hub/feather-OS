# Mullins CIK firmware

These are unmodified AMD firmware binaries from the upstream
[`linux-firmware`](https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git)
repository, for the Mullins/Radeon R2 graphics family. They are distributed in
binary form under the terms in [LICENSE.amdgpu](./LICENSE.amdgpu).

SHA-256:

| File | SHA-256 |
| --- | --- |
| `mullins_ce.bin` | `938d3f602ce9029ac6188bda2eea036c3b68572a50ff407374e6e43b0865f374` |
| `mullins_me.bin` | `bf462933ee4a6412b20c41f5bdf9ce1240c31ee691b3206348d00a6d024189d2` |
| `mullins_mec.bin` | `aeffabb7bdd3d4dfe9f26f3f7dc5ac5d0eb34d435c978fca1a924ed45bb584b0` |
| `mullins_pfp.bin` | `11e6b126b1528374ee5d763edbf13b4966a35169e9ac8028f735e617cbf4211f` |
| `mullins_rlc.bin` | `21e4d2973b8388864fb489a3c7cbbc55a13b787b884027ff79bb4cd71ed86ce1` |
| `mullins_sdma.bin` | `638602157d38a25e584e81710c9c3a36731c52599d92e010b77dd53890dc662a` |
| `mullins_sdma1.bin` | `8bb8fc3280153dbc9dc545d3ec046fa38361be5acf7e6f956aa0fd57196c84b8` |

Packaging the firmware does not itself initialize the GPU or provide
accelerated rendering. Feather's initial CIK SDMA microcode-transfer sequence
is adapted from Linux's `drivers/gpu/drm/amd/amdgpu/cik_sdma.c` and is covered
by [the accompanying MIT license notice](../../kernel/AMDGPU_CIK_LICENSE.txt).
The engines remain halted because GPU memory management and command rings are
not implemented.
