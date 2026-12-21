# Plugin PRX de kernel. Equivale a BUILD_PRX=1 + USE_KERNEL_LIBS=1 do
# pspsdk (psp/sdk/lib/build.mak, linhas 73-91), via add_prx_module do pspdev
# (psp/share/AddPrxModule.cmake).

# Stubs do SystemCtrl do ARK-4, só das funções usadas (docs/DECISOES.md, D-013).
set(ARK4_DIR ${PROJECT_SOURCE_DIR}/third_party/ark4)
add_library(nt_sctrl_stubs STATIC
    stubs/sctrl_0000.S   # IMPORT_START SystemCtrlForKernel
    stubs/sctrl_0007.S   # sctrlHENFindFunction
    stubs/sctrl_0008.S   # sctrlHENPatchSyscall
    stubs/sctrl_0045.S   # sctrlGetInitPARAM
)
target_include_directories(nt_sctrl_stubs PRIVATE ${ARK4_DIR}/libs/SystemCtrlForKernel)

add_prx_module(ntrophy main.c hook.c nt_log.c ach_psp.c rc_alloc.c exports.exp)

target_compile_options(ntrophy PRIVATE ${NT_WARNINGS} -fno-exceptions)
target_include_directories(ntrophy PRIVATE ${PROJECT_SOURCE_DIR}/third_party/rcheevos/src)   # rhash/md5.h
target_link_options(ntrophy PRIVATE -nostdlib)
# Grupo: o rcheevos (via nt_core) usa funções do SysclibForKernel (pspkernel)
# e de ponto flutuante do libgcc, e a ordem simples de -l não resolve isso.
target_link_libraries(ntrophy PRIVATE
    -Wl,--start-group
    nt_core nt_rcheevos
    nt_sctrl_stubs
    pspge_driver psprtc_driver pspdebug pspdisplay_driver pspctrl_driver pspmodinfo pspsdk pspkernel
    gcc
    -Wl,--end-group
)

# Orçamento: PRX com até 150 KB (ESPECIFICACAO.md, seção 2).
add_custom_command(TARGET ntrophy POST_BUILD
    COMMAND ${CMAKE_COMMAND} -DFILE=$<TARGET_FILE:ntrophy>.prx -DMAX_BYTES=153600
            -P ${PROJECT_SOURCE_DIR}/cmake/CheckSize.cmake
    COMMENT "Verificando tamanho de ntrophy.prx")

# Layout pronto para copiar para a raiz do Memory Stick.
add_custom_command(TARGET ntrophy POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/out/seplugins
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:ntrophy>.prx
            ${CMAKE_BINARY_DIR}/out/seplugins/ntrophy.prx)
