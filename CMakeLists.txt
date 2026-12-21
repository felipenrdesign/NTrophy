cmake_minimum_required(VERSION 3.20)

project(NTrophy VERSION 0.0.1 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Tipo de build" FORCE)
endif()

set(NT_WARNINGS -Wall -Wextra)

# Identificador do build (commit), mostrado no gerenciador para saber qual versão está no PSP.
execute_process(COMMAND git rev-parse --short HEAD WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
                OUTPUT_VARIABLE NT_BUILD_ID OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT NT_BUILD_ID)
    set(NT_BUILD_ID "local")
endif()

if(PSP)
    # ---------------------------------------------------------------- alvo psp
    # Toolchain do pspdev (psp-cmake). O pspdev.cmake define
    # _PSP_FW_VERSION=600; o projeto mira 6.61 (ESPECIFICACAO.md, seção 5).
    enable_language(ASM)   # stubs do SystemCtrl (plugin/stubs)
    remove_definitions(-D_PSP_FW_VERSION=600)
    add_compile_definitions(_PSP_FW_VERSION=661)
    # -G0: sem small data, necessário para PRX realocáveis (mesmas flags dos
    # módulos do ARK-4, por exemplo extras/modules/deadef/Makefile).
    add_compile_options(-Os -G0 -fno-pic -fshort-wchar -mno-check-zero-division)

    add_subdirectory(core)
    add_subdirectory(plugin)
    add_subdirectory(manager)
else()
    # --------------------------------------------------------------- alvo host
    option(NTROPHY_HOST "Build de host com testes" ON)
    option(NTROPHY_SANITIZE "ASan e UBSan nos testes de host" ON)
    if(NOT NTROPHY_HOST)
        message(FATAL_ERROR "Sem toolchain PSP: use psp-cmake ou -DNTROPHY_HOST=ON")
    endif()

    list(APPEND NT_WARNINGS -Wpedantic -Wshadow -Wstrict-prototypes -Werror)
    if(NTROPHY_SANITIZE AND NOT MSVC)
        add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer
                            -fno-sanitize-recover=all -g)
        add_link_options(-fsanitize=address,undefined)
    endif()

    # Fuzzing: o core precisa da instrumentação de cobertura do libFuzzer.
    option(NTROPHY_FUZZ "Alvos do libFuzzer (clang)" OFF)
    if(NTROPHY_FUZZ)
        add_compile_options(-fsanitize=fuzzer-no-link)
    endif()

    enable_testing()
    add_subdirectory(core)
    add_subdirectory(tools/gen_font)
    add_subdirectory(tests)
endif()
