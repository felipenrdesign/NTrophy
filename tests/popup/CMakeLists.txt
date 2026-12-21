# Imagens de referência do popup (ESPECIFICACAO.md, seções 7 e 14).

add_library(nt_stb STATIC stb_impl.c)
target_include_directories(nt_stb SYSTEM PUBLIC ${PROJECT_SOURCE_DIR}/third_party/stb)
target_compile_options(nt_stb PRIVATE -w)
target_link_libraries(nt_stb PUBLIC m)

add_library(nt_scenes STATIC scenes.c)
target_include_directories(nt_scenes PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(nt_scenes PUBLIC nt_core)
target_compile_options(nt_scenes PRIVATE ${NT_WARNINGS})

add_executable(test_popup_ref test_popup_ref.c)
target_link_libraries(test_popup_ref PRIVATE nt_scenes nt_stb)
target_compile_options(test_popup_ref PRIVATE ${NT_WARNINGS})
add_test(NAME test_popup_ref
    COMMAND test_popup_ref ${PROJECT_SOURCE_DIR}/tests/ref/popup)

add_executable(popup_preview popup_preview.c)
target_link_libraries(popup_preview PRIVATE nt_scenes nt_stb)
target_compile_options(popup_preview PRIVATE ${NT_WARNINGS})

# Regenera referências e prévias depois de aprovar uma mudança visual:
#   cmake --build build-host --target update_popup_refs
add_custom_target(update_popup_refs
    COMMAND ${CMAKE_COMMAND} -E make_directory ${PROJECT_SOURCE_DIR}/tests/ref/popup
    COMMAND ${CMAKE_COMMAND} -E make_directory ${PROJECT_SOURCE_DIR}/docs/popup
    COMMAND popup_preview ${PROJECT_SOURCE_DIR}/tests/ref/popup ${PROJECT_SOURCE_DIR}/docs/popup
    DEPENDS popup_preview
    COMMENT "Regenerando tests/ref/popup e docs/popup")
