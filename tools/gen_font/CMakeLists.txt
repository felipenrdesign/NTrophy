# Gerador do atlas de fonte (só no host). Ver docs/DECISOES.md, D-008 e D-010.
add_executable(gen_font gen_font.c)
target_include_directories(gen_font SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/stb)
target_link_libraries(gen_font PRIVATE m)
# stb_truetype não é código nosso: sem -Werror e sem sanitizers aqui.
target_compile_options(gen_font PRIVATE -w -fno-sanitize=all)
target_link_options(gen_font PRIVATE -fno-sanitize=all)

set(NT_FONT_ARGS
    nt_font_title:${PROJECT_SOURCE_DIR}/assets/fonts/MPLUS1p-Bold.ttf:12:0.85
    nt_font_body:${PROJECT_SOURCE_DIR}/assets/fonts/MPLUS1p-Medium.ttf:12:0.85)

# Regenera o arquivo versionado: cmake --build build-host --target update_font
add_custom_target(update_font
    COMMAND gen_font ${PROJECT_SOURCE_DIR}/core/src/nt_font_data.c ${NT_FONT_ARGS}
    DEPENDS gen_font
    COMMENT "Regenerando core/src/nt_font_data.c")

# Falha se o arquivo versionado não corresponder às fontes e ao gerador.
add_test(NAME font_data_up_to_date
    COMMAND ${CMAKE_COMMAND}
        -DGEN=$<TARGET_FILE:gen_font>
        -DOUT=${CMAKE_CURRENT_BINARY_DIR}/nt_font_data.c
        -DREF=${PROJECT_SOURCE_DIR}/core/src/nt_font_data.c
        "-DARGS=${NT_FONT_ARGS}"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/check_font.cmake)
