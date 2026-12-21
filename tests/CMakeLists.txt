# Testes de host (ESPECIFICACAO.md, seção 14). Rodam com ASan e UBSan.

add_library(nt_fakefs STATIC fakefs.c)
target_link_libraries(nt_fakefs PUBLIC nt_core)
target_include_directories(nt_fakefs PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(nt_fakefs PRIVATE ${NT_WARNINGS})

function(nt_add_test name)
    add_executable(${name} ${name}.c)
    target_link_libraries(${name} PRIVATE nt_core nt_fakefs)
    target_compile_options(${name} PRIVATE ${NT_WARNINGS})
    add_test(NAME ${name} COMMAND ${name})
endfunction()

nt_add_test(test_crc32)
nt_add_test(test_platform)
nt_add_test(test_pixel)
nt_add_test(test_font)
nt_add_test(test_overlay)
nt_add_test(test_trophy)
nt_add_test(test_journal)
nt_add_test(test_store)
nt_add_test(test_fuzz)
nt_add_test(test_set)
nt_add_test(test_ach_sim)
nt_add_test(test_port)
add_library(nt_ui_sample STATIC ui/ui_sample.c)
target_link_libraries(nt_ui_sample PUBLIC nt_ui)
target_compile_options(nt_ui_sample PRIVATE ${NT_WARNINGS})
nt_add_test(test_library)
target_link_libraries(test_library PRIVATE nt_ui_sample)
target_include_directories(test_library PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
add_executable(ui_bench ui/ui_bench.c)
target_link_libraries(ui_bench PRIVATE nt_ui_sample)
add_executable(ui_preview ui/ui_preview.c)
target_link_libraries(ui_preview PRIVATE nt_ui_sample nt_stb)
# cmake --build build-host --target update_ui_preview
add_custom_target(update_ui_preview
    COMMAND ${CMAKE_COMMAND} -E make_directory ${PROJECT_SOURCE_DIR}/docs/gerenciador
    COMMAND ui_preview ${PROJECT_SOURCE_DIR}/docs/gerenciador
    DEPENDS ui_preview)
target_link_libraries(test_port PRIVATE m)

# Fuzzing guiado por cobertura (clang): cmake -DNTROPHY_FUZZ=ON
#   ./build-host/tests/fuzz_trophy -max_total_time=60
if(NTROPHY_FUZZ)
    foreach(target fuzz_trophy fuzz_journal)
        add_executable(${target} fuzz/${target}.c)
        target_link_libraries(${target} PRIVATE nt_core)
        target_compile_options(${target} PRIVATE -fsanitize=fuzzer)
        target_link_options(${target} PRIVATE -fsanitize=fuzzer)
    endforeach()
endif()

add_subdirectory(popup)

# Ferramentas Python (tools/): conversor do JSON do RA e leitor dos arquivos.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME test_tools COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_tools.py)
endif()

add_test(NAME core_no_pspsdk
    COMMAND ${CMAKE_COMMAND} -DCORE_DIR=${PROJECT_SOURCE_DIR}/core
            -P ${CMAKE_CURRENT_SOURCE_DIR}/check_core_portable.cmake)
