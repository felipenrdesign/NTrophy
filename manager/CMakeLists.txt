# Gerenciador (EBOOT.PBP) em modo usuário.
add_executable(ntrophy_manager main.c)
target_compile_options(ntrophy_manager PRIVATE ${NT_WARNINGS})
target_link_libraries(ntrophy_manager PRIVATE
    nt_core
    pspdebug pspdisplay pspge pspctrl
)

# create_pbp_file vem de psp/share/CreatePBP.cmake do pspdev.
create_pbp_file(
    TARGET ntrophy_manager
    TITLE "NTrophy"
    VERSION 00.01
    OUTPUT_DIR ${CMAKE_BINARY_DIR}/out/PSP/GAME/NTrophy
)
