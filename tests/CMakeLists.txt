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
nt_add_test(test_config)
nt_add_test(test_ach_sim)
nt_add_test(test_port)
nt_add_test(test_net)
nt_add_test(test_profile)
target_link_libraries(test_profile PRIVATE nt_net)
target_compile_definitions(test_profile PRIVATE _GNU_SOURCE)   # memmem
target_link_libraries(test_net PRIVATE nt_net)
target_compile_definitions(test_net PRIVATE _POSIX_C_SOURCE=200809L)   # gmtime_r de referência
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
# Referências em C para o pc_sync: hash do RA (rhash do rcheevos) e incorporação.
set(RC_DIR ${PROJECT_SOURCE_DIR}/third_party/rcheevos)
file(GLOB RC_HASH_SRC ${RC_DIR}/src/rhash/*.c)
add_executable(rc_hash_cli pc/rc_hash_cli.c ${RC_HASH_SRC} ${RC_DIR}/src/rc_util.c ${RC_DIR}/src/rc_compat.c)
target_include_directories(rc_hash_cli PRIVATE ${RC_DIR}/include ${RC_DIR}/src)
target_compile_definitions(rc_hash_cli PRIVATE RC_NO_THREADS _GNU_SOURCE)
target_compile_options(rc_hash_cli PRIVATE -w -fno-sanitize=all)
target_link_options(rc_hash_cli PRIVATE -fno-sanitize=all)
set_target_properties(rc_hash_cli PROPERTIES C_STANDARD 99 C_EXTENSIONS ON)   # strcasecmp, strdup
add_executable(nt_merge_cli pc/nt_merge_cli.c)
target_link_libraries(nt_merge_cli PRIVATE nt_core)

if(Python3_Interpreter_FOUND)
    add_test(NAME test_tools COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_tools.py)
    add_executable(nt_ra_cli pc/nt_ra_cli.c)
    target_link_libraries(nt_ra_cli PRIVATE nt_ra)
    add_test(NAME test_ra COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_ra.py $<TARGET_FILE:nt_ra_cli>)
    add_executable(tls_cli net/tls_cli.c)
    target_link_libraries(tls_cli PRIVATE nt_net)
    add_test(NAME test_tls COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_tls.py $<TARGET_FILE:tls_cli>)
    add_test(NAME test_pc_sync COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_pc_sync.py
             $<TARGET_FILE:rc_hash_cli> $<TARGET_FILE:nt_merge_cli>)
endif()

add_test(NAME core_no_pspsdk
    COMMAND ${CMAKE_COMMAND} -DCORE_DIR=${PROJECT_SOURCE_DIR}/core
            -P ${CMAKE_CURRENT_SOURCE_DIR}/check_core_portable.cmake)
