# Gerador do atlas de fonte (só no host). Ver docs/DECISOES.md, D-008, D-010 e D-031.
add_executable(gen_font gen_font.c)
target_include_directories(gen_font SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/stb)
target_link_libraries(gen_font PRIVATE m)
# stb_truetype não é código nosso: sem -Werror e sem sanitizers aqui.
target_compile_options(gen_font PRIVATE -w -fno-sanitize=all)
target_link_options(gen_font PRIVATE -fno-sanitize=all)

set(F ${PROJECT_SOURCE_DIR}/assets/fonts)
# Popup (vai no plugin): core/src/nt_font_data.c
set(NT_FONT_ARGS
    nt_font_title:${F}/MPLUS1p-Bold.ttf:12:0.85
    nt_font_body:${F}/MPLUS1p-Medium.ttf:12:0.85)
# Interface do gerenciador (só no EBOOT): core/src/nt_font_ui.c
set(NT_FONT_UI_ARGS
    nt_font_small:${F}/MPLUS1p-Medium.ttf:10:0.85
    nt_font_large:${F}/MPLUS1p-Bold.ttf:16:0.9)

# Regenera os arquivos versionados: cmake --build build-host --target update_font
add_custom_target(update_font
    COMMAND gen_font ${PROJECT_SOURCE_DIR}/core/src/nt_font_data.c ${NT_FONT_ARGS}
    COMMAND gen_font ${PROJECT_SOURCE_DIR}/core/src/nt_font_ui.c ${NT_FONT_UI_ARGS}
    DEPENDS gen_font
    COMMENT "Regenerando core/src/nt_font_data.c e nt_font_ui.c")

# Falham se os arquivos versionados não corresponderem às fontes e ao gerador.
foreach(pair "font_data_up_to_date|nt_font_data.c|NT_FONT_ARGS" "font_ui_up_to_date|nt_font_ui.c|NT_FONT_UI_ARGS")
    string(REPLACE "|" ";" parts "${pair}")
    list(GET parts 0 test_name)
    list(GET parts 1 file)
    list(GET parts 2 var)
    add_test(NAME ${test_name}
        COMMAND ${CMAKE_COMMAND}
            -DGEN=$<TARGET_FILE:gen_font>
            -DOUT=${CMAKE_CURRENT_BINARY_DIR}/${file}
            -DREF=${PROJECT_SOURCE_DIR}/core/src/${file}
            "-DARGS=${${var}}"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/check_font.cmake)
endforeach()
