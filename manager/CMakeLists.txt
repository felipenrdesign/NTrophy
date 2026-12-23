# Gerenciador (EBOOT.PBP) em modo usuário.
# Stubs do SystemCtrlForUser do ARK-4: só sctrlKernelRand (entropia do TLS, D-043).
set(ARK4_DIR ${PROJECT_SOURCE_DIR}/third_party/ark4)
add_library(nt_sctrl_user_stubs STATIC stubs/sctrlu_0000.S stubs/sctrlu_0013.S)
target_include_directories(nt_sctrl_user_stubs PRIVATE ${ARK4_DIR}/libs/SystemCtrlForUser)

add_executable(ntrophy_manager main.c mgr_io.c mgr_config.c mgr_net.c stb_png.c)
target_include_directories(ntrophy_manager SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/stb)
set_source_files_properties(stb_png.c PROPERTIES COMPILE_OPTIONS "-w;-O2")
target_compile_options(ntrophy_manager PRIVATE ${NT_WARNINGS})
target_compile_definitions(ntrophy_manager PRIVATE NT_BUILD_ID="${NT_BUILD_ID}")
target_link_libraries(ntrophy_manager PRIVATE
    nt_ui nt_ra nt_core nt_net nt_sctrl_user_stubs
    pspopenpsid pspnet pspnet_inet pspnet_apctl pspnet_resolver
    pspgu psputility psprtc psppower pspdebug pspdisplay pspge pspctrl
)

# Imagens do EBOOT no XMB (opcionais): assets/eboot/ICON0.PNG (144x80) e
# PIC1.PNG (480x272). Sem elas, o XMB mostra o ícone padrão.
set(NT_EBOOT_IMAGES "")
if(EXISTS ${PROJECT_SOURCE_DIR}/assets/eboot/ICON0.PNG)
    list(APPEND NT_EBOOT_IMAGES ICON_PATH ${PROJECT_SOURCE_DIR}/assets/eboot/ICON0.PNG)
endif()
if(EXISTS ${PROJECT_SOURCE_DIR}/assets/eboot/PIC1.PNG)
    list(APPEND NT_EBOOT_IMAGES BACKGROUND_PATH ${PROJECT_SOURCE_DIR}/assets/eboot/PIC1.PNG)
endif()

# create_pbp_file vem de psp/share/CreatePBP.cmake do pspdev (pspsdk
# src/base/CreatePBP.cmake: ICON_PATH e BACKGROUND_PATH).
create_pbp_file(
    TARGET ntrophy_manager
    TITLE "NTrophy"
    VERSION 00.90
    OUTPUT_DIR ${CMAKE_BINARY_DIR}/out/PSP/GAME/NTrophy
    ${NT_EBOOT_IMAGES}
)
