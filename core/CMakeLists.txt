# Núcleo portável: C11, sem headers do pspsdk. Compilado para host e para PSP.

# rcheevos (third_party/rcheevos, v12.5.0): só o necessário para o
# rc_runtime, sem threads, sem asserts e sem rc_client (docs/DECISOES.md, D-029).
set(RC_DIR ${PROJECT_SOURCE_DIR}/third_party/rcheevos)
add_library(nt_rcheevos STATIC
    ${RC_DIR}/src/rcheevos/alloc.c
    ${RC_DIR}/src/rcheevos/condition.c
    ${RC_DIR}/src/rcheevos/condset.c
    ${RC_DIR}/src/rcheevos/consoleinfo.c
    ${RC_DIR}/src/rcheevos/format.c
    ${RC_DIR}/src/rcheevos/lboard.c
    ${RC_DIR}/src/rcheevos/memref.c
    ${RC_DIR}/src/rcheevos/operand.c
    ${RC_DIR}/src/rcheevos/richpresence.c
    ${RC_DIR}/src/rcheevos/runtime.c
    ${RC_DIR}/src/rcheevos/runtime_progress.c
    ${RC_DIR}/src/rcheevos/trigger.c
    ${RC_DIR}/src/rcheevos/value.c
    ${RC_DIR}/src/rhash/md5.c
    ${RC_DIR}/src/rc_util.c
)
target_include_directories(nt_rcheevos SYSTEM PUBLIC ${RC_DIR}/include)
target_include_directories(nt_rcheevos PRIVATE ${RC_DIR}/src)
target_compile_definitions(nt_rcheevos PRIVATE RC_NO_THREADS NDEBUG)
# Código de terceiros: sem -Werror. O C99 é o padrão do rcheevos.
set_target_properties(nt_rcheevos PROPERTIES C_STANDARD 99 C_EXTENSIONS OFF)
target_compile_options(nt_rcheevos PRIVATE -w)
if(PSP)
    target_sources(nt_rcheevos PRIVATE port/rc_psp_port.c)
    target_compile_options(nt_rcheevos PRIVATE -include ${CMAKE_CURRENT_SOURCE_DIR}/port/rc_psp_port.h)
else()
    target_link_libraries(nt_rcheevos PUBLIC m)   # fmod
    # O rcheevos usa &((T*)0)->campo em condset.c:236, que o UBSan do clang
    # acusa. É código de terceiros e funciona; o ASan continua ligado.
    target_compile_options(nt_rcheevos PRIVATE -fno-sanitize=undefined)
endif()

add_library(nt_core STATIC
    src/nt_ach.c
    src/nt_config.c
    src/nt_crc32.c
    src/nt_font.c
    src/nt_font_data.c
    src/nt_journal.c
    src/nt_overlay.c
    src/nt_pixel.c
    src/nt_platform.c
    src/nt_popup.c
    src/nt_set.c
    src/nt_store.c
    src/nt_trophy.c
    src/nt_sfo.c
    src/nt_library.c
)
target_include_directories(nt_core PUBLIC include)
target_compile_features(nt_core PUBLIC c_std_11)
set_target_properties(nt_core PROPERTIES C_EXTENSIONS OFF)
target_compile_options(nt_core PRIVATE ${NT_WARNINGS})
target_link_libraries(nt_core PUBLIC nt_rcheevos)

# Interface do gerenciador: fica fora do plugin (fontes maiores, mais código).
add_library(nt_ui STATIC
    src/nt_draw.c
    src/nt_font_ui.c
    src/nt_ui.c
)
target_link_libraries(nt_ui PUBLIC nt_core)
target_compile_options(nt_ui PRIVATE ${NT_WARNINGS})
if(PSP)
    target_compile_options(nt_ui PRIVATE -O2)   # desenho da interface: velocidade > tamanho
endif()

# A mistura roda a cada quadro com popup: no PSP vale trocar tamanho por
# velocidade só nesse arquivo (o resto fica com -Os).
if(PSP)
    set_source_files_properties(src/nt_pixel.c PROPERTIES COMPILE_OPTIONS "-O2")
endif()

# A regra de ouro (nenhum header do pspsdk em core/) é verificada pelo teste
# core_no_pspsdk em tests/CMakeLists.txt.
