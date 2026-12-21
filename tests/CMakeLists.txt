# Testes de host (ESPECIFICACAO.md, seção 14). Rodam com ASan e UBSan.

function(nt_add_test name)
    add_executable(${name} ${name}.c)
    target_link_libraries(${name} PRIVATE nt_core)
    target_compile_options(${name} PRIVATE ${NT_WARNINGS})
    add_test(NAME ${name} COMMAND ${name})
endfunction()

nt_add_test(test_crc32)
nt_add_test(test_platform)
nt_add_test(test_pixel)
nt_add_test(test_font)
nt_add_test(test_overlay)

add_subdirectory(popup)

add_test(NAME core_no_pspsdk
    COMMAND ${CMAKE_COMMAND} -DCORE_DIR=${PROJECT_SOURCE_DIR}/core
            -P ${CMAKE_CURRENT_SOURCE_DIR}/check_core_portable.cmake)
