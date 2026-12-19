if(NOT EXISTS "${ISO}")
    message(FATAL_ERROR "UEFI ISO does not exist: ${ISO}")
endif()

execute_process(
    COMMAND "${XORRISO}" -indev "${ISO}" -report_el_torito as_mkisofs
    RESULT_VARIABLE report_result
    OUTPUT_VARIABLE report_output
    ERROR_VARIABLE report_error
)

if(NOT report_result EQUAL 0)
    message(FATAL_ERROR "Could not inspect UEFI ISO: ${report_error}")
endif()

set(report "${report_output}\n${report_error}")
string(FIND "${report}" "EFI/BOOT/efiboot.img" efi_boot_index)
string(REGEX MATCH "(^|\n)-b[ \t]" bios_boot_entry "${report}")

if(efi_boot_index EQUAL -1 OR NOT bios_boot_entry STREQUAL "")
    message(FATAL_ERROR "ISO must contain a UEFI boot entry and no BIOS boot entry:\n${report}")
endif()

execute_process(
    COMMAND "${XORRISO}" -indev "${ISO}" -ls "/LICENSES/*"
    RESULT_VARIABLE license_result
    OUTPUT_VARIABLE license_output
    ERROR_VARIABLE license_error
)

if(NOT license_result EQUAL 0 OR
   NOT license_output MATCHES "AMD-FIRMWARE-LICENSE\\.txt" OR
   NOT license_output MATCHES "AMDGPU-CIK-LICENSE\\.txt")
    message(FATAL_ERROR "ISO is missing AMD firmware or CIK code license notices:\n${license_error}\n${license_output}")
endif()
