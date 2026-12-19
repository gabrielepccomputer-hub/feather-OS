execute_process(
    COMMAND "${OBJDUMP}" -p "${IMAGE}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE headers
    ERROR_VARIABLE error
)

if(NOT result EQUAL 0)
    message(FATAL_ERROR "Could not inspect UEFI image: ${error}")
endif()

if(NOT headers MATCHES "pei-x86-64" OR
   NOT headers MATCHES "Magic[ \t]+020b" OR
   NOT headers MATCHES "Subsystem[ \t]+0000000a")
    message(FATAL_ERROR "Image is not an x86_64 EFI application")
endif()
