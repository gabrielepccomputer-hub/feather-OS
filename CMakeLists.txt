cmake_minimum_required(VERSION 3.20)
project(FeatherOS LANGUAGES CXX)

include(CTest)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" AND
   CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
    add_executable(feather-kernel kernel/src/main.cpp kernel/src/pci.cpp)
    target_include_directories(feather-kernel PRIVATE kernel/include)
    target_compile_features(feather-kernel PRIVATE cxx_std_20)
    target_compile_options(feather-kernel PRIVATE
        -ffreestanding
        -fno-exceptions
        -fno-rtti
        -fno-stack-protector
        -fno-pic
        -mno-red-zone
        -mcmodel=kernel
        -Wall
        -Wextra
    )
    target_link_options(feather-kernel PRIVATE
        -nostdlib
        -static
        "-Wl,-T,${CMAKE_CURRENT_SOURCE_DIR}/kernel/linker.ld"
        -Wl,--build-id=none
        -Wl,-z,max-page-size=0x1000
    )
    set_target_properties(feather-kernel PROPERTIES
        LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/linker.ld"
        SUFFIX ".elf"
    )
else()
    message(STATUS "Skipping the x86_64 bare-metal kernel for this compiler/architecture.")
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" AND
   CMAKE_SYSTEM_NAME STREQUAL "Linux" AND
   CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
    enable_language(ASM)
    add_executable(feather-debug-kernel
        kernel/src/debug_boot.S
        kernel/src/debug_main.cpp
        kernel/src/debug_pci.cpp
    )
    target_include_directories(feather-debug-kernel PRIVATE kernel/include)
    target_compile_features(feather-debug-kernel PRIVATE cxx_std_20)
    target_compile_options(feather-debug-kernel PRIVATE
        -m32
        -ffreestanding
        -fno-exceptions
        -fno-rtti
        -fno-stack-protector
        -fno-pic
        -fno-pie
        -fno-use-cxa-atexit
        -Wall
        -Wextra
    )
    target_link_options(feather-debug-kernel PRIVATE
        -m32
        -nostdlib
        -static
        "-Wl,-T,${CMAKE_CURRENT_SOURCE_DIR}/kernel/debug-linker.ld"
        -Wl,--build-id=none
    )
    set_target_properties(feather-debug-kernel PROPERTIES
        LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/debug-linker.ld"
        SUFFIX ".elf"
    )

    if(BUILD_TESTING)
        add_test(
            NAME feather-debug-kernel-multiboot-header
            COMMAND "${CMAKE_COMMAND}"
                "-DKERNEL=$<TARGET_FILE:feather-debug-kernel>"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_multiboot_header.cmake"
        )
    endif()

    find_program(GRUB_MKRESCUE grub-mkrescue)
    find_program(XORRISO xorriso)
    if(GRUB_MKRESCUE AND XORRISO)
        set(FEATHER_DESKTOP_ISO_ROOT
            "${CMAKE_CURRENT_BINARY_DIR}/feather-desktop-v3-iso-root")
        set(FEATHER_DESKTOP_ISO "${CMAKE_CURRENT_BINARY_DIR}/feather-desktop-v3.iso")
        add_custom_command(
            OUTPUT "${FEATHER_DESKTOP_ISO}"
            COMMAND "${CMAKE_COMMAND}" -E rm -rf "${FEATHER_DESKTOP_ISO_ROOT}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory
                "${FEATHER_DESKTOP_ISO_ROOT}/boot/grub"
            COMMAND "${CMAKE_COMMAND}" -E copy
                "$<TARGET_FILE:feather-debug-kernel>"
                "${FEATHER_DESKTOP_ISO_ROOT}/boot/feather-debug-kernel.elf"
            COMMAND "${CMAKE_COMMAND}" -E copy
                "${CMAKE_CURRENT_SOURCE_DIR}/kernel/boot/grub/grub.cfg"
                "${FEATHER_DESKTOP_ISO_ROOT}/boot/grub/grub.cfg"
            COMMAND "${GRUB_MKRESCUE}" "--modules=all_video gfxterm multiboot"
                -o "${FEATHER_DESKTOP_ISO}" "${FEATHER_DESKTOP_ISO_ROOT}"
            DEPENDS feather-debug-kernel
                "${CMAKE_CURRENT_SOURCE_DIR}/kernel/boot/grub/grub.cfg"
            VERBATIM
        )
        add_custom_target(feather-desktop-v3-iso DEPENDS "${FEATHER_DESKTOP_ISO}")
        add_custom_target(feather-desktop-v2-iso)
        add_dependencies(feather-desktop-v2-iso feather-desktop-v3-iso)
        add_custom_target(feather-desktop-iso)
        add_dependencies(feather-desktop-iso feather-desktop-v3-iso)
        add_custom_target(feather-diagnostics-ui-iso)
        add_dependencies(feather-diagnostics-ui-iso feather-desktop-iso)
        add_custom_target(feather-graphics-debug-iso)
        add_dependencies(feather-graphics-debug-iso feather-desktop-iso)
        add_custom_target(feather-debug-iso)
        add_dependencies(feather-debug-iso feather-desktop-iso)
    else()
        message(STATUS "Install grub-pc-bin and xorriso to enable graphics/debug ISO targets.")
    endif()
endif()

find_program(FEATHER_CLANGXX clang++)
find_program(FEATHER_PE_LINKER ld)
find_program(FEATHER_OBJDUMP objdump)
if(FEATHER_CLANGXX AND FEATHER_PE_LINKER)
    set(FEATHER_UEFI_IMAGE "${CMAKE_CURRENT_BINARY_DIR}/feather-uefi-kernel.efi")
    set(FEATHER_UEFI_OBJECT "${CMAKE_CURRENT_BINARY_DIR}/feather-uefi-kernel.obj")
    add_custom_command(
        OUTPUT "${FEATHER_UEFI_IMAGE}"
        COMMAND "${FEATHER_CLANGXX}"
            --target=x86_64-pc-win32-coff
            "-I${CMAKE_CURRENT_SOURCE_DIR}/kernel/include"
            -std=c++20
            -ffreestanding
            -fshort-wchar
            -fno-exceptions
            -fno-rtti
            -fno-stack-protector
            -fno-builtin
            -mno-red-zone
            -O2
            -Wall
            -Wextra
            -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/src/uefi_kernel.cpp"
            -o "${FEATHER_UEFI_OBJECT}"
        COMMAND "${FEATHER_PE_LINKER}"
            -mi386pep
            --subsystem 10
            --entry efi_main
            -o "${FEATHER_UEFI_IMAGE}"
            "${FEATHER_UEFI_OBJECT}"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/src/uefi_kernel.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/kernel/include/feather/contiguous_page_allocator.hpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/kernel/include/feather/cik_firmware.hpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/kernel/include/feather/cik_sdma.hpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/kernel/include/feather/pci_bar.hpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/kernel/include/feather/x86_64_identity_map.hpp"
        VERBATIM
    )
    add_custom_target(feather-uefi-kernel DEPENDS "${FEATHER_UEFI_IMAGE}")
    if(BUILD_TESTING AND FEATHER_OBJDUMP)
        add_test(
            NAME feather-uefi-image-format
            COMMAND "${CMAKE_COMMAND}"
                "-DIMAGE=${FEATHER_UEFI_IMAGE}"
                "-DOBJDUMP=${FEATHER_OBJDUMP}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_uefi_image.cmake"
        )
    endif()

    find_program(FEATHER_XORRISO xorriso)
    find_program(FEATHER_MFORMAT mformat)
    find_program(FEATHER_MMD mmd)
    find_program(FEATHER_MCOPY mcopy)
    if(FEATHER_XORRISO AND FEATHER_MFORMAT AND FEATHER_MMD AND FEATHER_MCOPY)
        set(FEATHER_CIK_FIRMWARE_FILES
            "${CMAKE_CURRENT_SOURCE_DIR}/firmware/amdgpu/mullins_ce.bin"
            "${CMAKE_CURRENT_SOURCE_DIR}/firmware/amdgpu/mullins_me.bin"
            "${CMAKE_CURRENT_SOURCE_DIR}/firmware/amdgpu/mullins_mec.bin"
            "${CMAKE_CURRENT_SOURCE_DIR}/firmware/amdgpu/mullins_pfp.bin"
            "${CMAKE_CURRENT_SOURCE_DIR}/firmware/amdgpu/mullins_rlc.bin"
            "${CMAKE_CURRENT_SOURCE_DIR}/firmware/amdgpu/mullins_sdma.bin"
            "${CMAKE_CURRENT_SOURCE_DIR}/firmware/amdgpu/mullins_sdma1.bin"
        )
        set(FEATHER_UEFI_ISO_ROOT
            "${CMAKE_CURRENT_BINARY_DIR}/feather-uefi-iso-root")
        set(FEATHER_UEFI_ESP_IMAGE
            "${FEATHER_UEFI_ISO_ROOT}/EFI/BOOT/efiboot.img")
        set(FEATHER_UEFI_ISO "${CMAKE_CURRENT_BINARY_DIR}/feather-uefi.iso")
        add_custom_command(
            OUTPUT "${FEATHER_UEFI_ISO}"
            COMMAND "${CMAKE_COMMAND}" -E rm -rf "${FEATHER_UEFI_ISO_ROOT}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory
                "${FEATHER_UEFI_ISO_ROOT}/EFI/BOOT"
            COMMAND "${CMAKE_COMMAND}" -E make_directory
                "${FEATHER_UEFI_ISO_ROOT}/LICENSES"
            COMMAND "${CMAKE_COMMAND}" -E copy
                "${FEATHER_UEFI_IMAGE}"
                "${FEATHER_UEFI_ISO_ROOT}/EFI/BOOT/BOOTX64.EFI"
            COMMAND "${CMAKE_COMMAND}" -E copy
                "${CMAKE_CURRENT_SOURCE_DIR}/firmware/amdgpu/LICENSE.amdgpu"
                "${FEATHER_UEFI_ISO_ROOT}/LICENSES/AMD-FIRMWARE-LICENSE.txt"
            COMMAND "${CMAKE_COMMAND}" -E copy
                "${CMAKE_CURRENT_SOURCE_DIR}/kernel/AMDGPU_CIK_LICENSE.txt"
                "${FEATHER_UEFI_ISO_ROOT}/LICENSES/AMDGPU-CIK-LICENSE.txt"
            COMMAND "${FEATHER_MFORMAT}" -C -i "${FEATHER_UEFI_ESP_IMAGE}" -f 1440 ::
            COMMAND "${FEATHER_MMD}" -i "${FEATHER_UEFI_ESP_IMAGE}" ::/EFI
            COMMAND "${FEATHER_MMD}" -i "${FEATHER_UEFI_ESP_IMAGE}" ::/EFI/BOOT
            COMMAND "${FEATHER_MMD}" -i "${FEATHER_UEFI_ESP_IMAGE}" ::/EFI/FEATHER
            COMMAND "${FEATHER_MCOPY}" -i "${FEATHER_UEFI_ESP_IMAGE}"
                "${FEATHER_UEFI_IMAGE}" ::/EFI/BOOT/BOOTX64.EFI
            COMMAND "${FEATHER_MCOPY}" -i "${FEATHER_UEFI_ESP_IMAGE}"
                ${FEATHER_CIK_FIRMWARE_FILES} ::/EFI/FEATHER
            COMMAND "${FEATHER_XORRISO}" -as mkisofs
                -R -J -V FEATHER_UEFI
                -o "${FEATHER_UEFI_ISO}"
                -eltorito-alt-boot
                -e EFI/BOOT/efiboot.img
                -no-emul-boot
                "${FEATHER_UEFI_ISO_ROOT}"
            COMMAND "${CMAKE_COMMAND}"
                "-DISO=${FEATHER_UEFI_ISO}"
                "-DXORRISO=${FEATHER_XORRISO}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_uefi_iso.cmake"
            DEPENDS feather-uefi-kernel "${FEATHER_UEFI_IMAGE}"
                ${FEATHER_CIK_FIRMWARE_FILES}
                "${CMAKE_CURRENT_SOURCE_DIR}/firmware/amdgpu/LICENSE.amdgpu"
                "${CMAKE_CURRENT_SOURCE_DIR}/kernel/AMDGPU_CIK_LICENSE.txt"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_uefi_iso.cmake"
            VERBATIM
        )
        add_custom_target(feather-uefi-iso DEPENDS "${FEATHER_UEFI_ISO}")
        add_custom_target(feather-live-iso)
        add_dependencies(feather-live-iso feather-uefi-iso)
    else()
        message(STATUS "Install xorriso and mtools to enable the UEFI-only ISO target.")
    endif()
else()
    message(STATUS "Install clang++ and binutils to enable the x86_64 UEFI kernel target.")
endif()

add_executable(feather-sdk sdk/src/feather_sdk.cpp)
target_compile_features(feather-sdk PRIVATE cxx_std_20)
target_compile_options(feather-sdk PRIVATE -Wall -Wextra -Wpedantic)

add_executable(feather-soft3d-demo examples/soft3d_triangle.cpp)
target_compile_features(feather-soft3d-demo PRIVATE cxx_std_20)
target_include_directories(feather-soft3d-demo PRIVATE sdk/include)
target_compile_options(feather-soft3d-demo PRIVATE -Wall -Wextra -Wpedantic)

if(BUILD_TESTING)
    add_test(
        NAME feather-sdk-package-roundtrip
        COMMAND "${CMAKE_COMMAND}"
            "-DSDK=$<TARGET_FILE:feather-sdk>"
            "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/sdk-test"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/sdk_package_test.cmake"
    )
    add_executable(feather-soft3d-test tests/soft3d_test.cpp)
    target_compile_features(feather-soft3d-test PRIVATE cxx_std_20)
    target_include_directories(feather-soft3d-test PRIVATE sdk/include)
    target_compile_options(feather-soft3d-test PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME feather-soft3d COMMAND feather-soft3d-test)

    add_executable(feather-pci-test tests/pci_test.cpp)
    target_compile_features(feather-pci-test PRIVATE cxx_std_20)
    target_include_directories(feather-pci-test PRIVATE kernel/include)
    target_compile_options(feather-pci-test PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME feather-pci-device-classification COMMAND feather-pci-test)

    add_executable(feather-paging-test tests/paging_test.cpp)
    target_compile_features(feather-paging-test PRIVATE cxx_std_20)
    target_include_directories(feather-paging-test PRIVATE kernel/include)
    target_compile_options(feather-paging-test PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME feather-x86-identity-map COMMAND feather-paging-test)

    add_executable(feather-cik-firmware-test tests/cik_firmware_test.cpp)
    target_compile_features(feather-cik-firmware-test PRIVATE cxx_std_20)
    target_include_directories(feather-cik-firmware-test PRIVATE kernel/include)
    target_compile_options(feather-cik-firmware-test PRIVATE -Wall -Wextra -Wpedantic)
    add_test(
        NAME feather-cik-sdma-firmware
        COMMAND feather-cik-firmware-test
            "${CMAKE_CURRENT_SOURCE_DIR}/firmware/amdgpu/mullins_sdma.bin"
    )
    add_executable(feather-cik-sdma-test tests/cik_sdma_test.cpp)
    target_compile_features(feather-cik-sdma-test PRIVATE cxx_std_20)
    target_include_directories(feather-cik-sdma-test PRIVATE kernel/include)
    target_compile_options(feather-cik-sdma-test PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME feather-cik-sdma-packets COMMAND feather-cik-sdma-test)

    add_executable(amdgpu_bringup_smoke_test
        tests/amdgpu_bringup_smoke_test.cpp)
    target_compile_features(amdgpu_bringup_smoke_test PRIVATE cxx_std_20)
    target_include_directories(amdgpu_bringup_smoke_test PRIVATE
        kernel/include
        kernel/drivers/amdgpu
    )
    target_compile_options(amdgpu_bringup_smoke_test PRIVATE
        -Wall
        -Wextra
    )
    add_test(
        NAME amdgpu_bringup_smoke_test
        COMMAND amdgpu_bringup_smoke_test
    )
endif()
