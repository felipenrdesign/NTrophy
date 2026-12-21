# Gerenciador (EBOOT.PBP) em modo usuário.
add_executable(ntrophy_manager main.c mgr_io.c mgr_config.c)
target_compile_options(ntrophy_manager PRIVATE ${NT_WARNINGS})
target_compile_definitions(ntrophy_manager PRIVATE NT_BUILD_ID="${NT_BUILD_ID}")
target_link_libraries(ntrophy_manager PRIVATE
    nt_ui nt_core
    pspgu psputility psprtc psppower pspdebug pspdisplay pspge pspctrl
)

# create_pbp_file vem de psp/share/CreatePBP.cmake do pspdev.
create_pbp_file(
    TARGET ntrophy_manager
    TITLE "NTrophy"
    VERSION 00.01
    OUTPUT_DIR ${CMAKE_BINARY_DIR}/out/PSP/GAME/NTrophy
)
