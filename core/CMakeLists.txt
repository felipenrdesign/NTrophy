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
    src/nt_profile.c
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

# mbedTLS 3.6.8 (third_party/mbedtls) para o HTTPS do gerenciador (D-043).
# Configuração própria em port/nt_mbedtls_config.h; os arquivos que ela não
# usa compilam vazios. O plugin não usa nada disto.
set(MBEDTLS_DIR ${PROJECT_SOURCE_DIR}/third_party/mbedtls)
if(NOT EXISTS ${MBEDTLS_DIR}/library/ssl_tls.c)
    message(FATAL_ERROR "falta o submódulo third_party/mbedtls: git submodule update --init third_party/mbedtls")
endif()
file(GLOB NT_MBEDTLS_SRC ${MBEDTLS_DIR}/library/*.c)
add_library(nt_mbedtls STATIC ${NT_MBEDTLS_SRC})
target_include_directories(nt_mbedtls SYSTEM PUBLIC ${MBEDTLS_DIR}/include ${CMAKE_CURRENT_SOURCE_DIR}/port)
target_include_directories(nt_mbedtls PRIVATE ${MBEDTLS_DIR}/library)
target_compile_definitions(nt_mbedtls PUBLIC "MBEDTLS_CONFIG_FILE=\"nt_mbedtls_config.h\"")
set_target_properties(nt_mbedtls PROPERTIES C_STANDARD 99 C_EXTENSIONS OFF)
target_compile_options(nt_mbedtls PRIVATE -w)
if(PSP)
    target_compile_options(nt_mbedtls PRIVATE -O2)   # handshake: velocidade > tamanho
endif()

# API do RA para o gerenciador (D-044): rc_api_* do rcheevos e a conversão
# para .set e hashes.dat. Só o gerenciador e os testes usam.
add_library(nt_ra STATIC
    src/nt_ra.c
    ${RC_DIR}/src/rapi/rc_api_common.c
    ${RC_DIR}/src/rapi/rc_api_info.c
    ${RC_DIR}/src/rapi/rc_api_runtime.c
    ${RC_DIR}/src/rapi/rc_api_user.c
    ${RC_DIR}/src/rc_compat.c
)
target_include_directories(nt_ra PUBLIC include)
target_include_directories(nt_ra PRIVATE ${RC_DIR}/src)
target_compile_definitions(nt_ra PRIVATE RC_NO_THREADS)
target_link_libraries(nt_ra PUBLIC nt_core)
set_target_properties(nt_ra PROPERTIES C_STANDARD 99 C_EXTENSIONS ON)
set_source_files_properties(
    ${RC_DIR}/src/rapi/rc_api_common.c ${RC_DIR}/src/rapi/rc_api_info.c
    ${RC_DIR}/src/rapi/rc_api_runtime.c ${RC_DIR}/src/rapi/rc_api_user.c ${RC_DIR}/src/rc_compat.c
    PROPERTIES COMPILE_OPTIONS "-w")
set_source_files_properties(src/nt_ra.c PROPERTIES COMPILE_OPTIONS "${NT_WARNINGS}")
if(NOT PSP)
    target_compile_options(nt_ra PRIVATE -fno-sanitize=undefined)   # rcheevos, como em nt_rcheevos
endif()

# Rede do gerenciador: TLS, HTTP e SNTP, portáveis.
add_library(nt_net STATIC src/nt_tls.c src/nt_ca_data.c src/nt_http.c src/nt_secret.c)
target_include_directories(nt_net PUBLIC include)
target_link_libraries(nt_net PUBLIC nt_mbedtls)
set_target_properties(nt_net PROPERTIES C_STANDARD 11 C_EXTENSIONS OFF)
target_compile_options(nt_net PRIVATE ${NT_WARNINGS})
set_source_files_properties(src/nt_ca_data.c PROPERTIES COMPILE_OPTIONS "-Wno-overlength-strings")

# A mistura roda a cada quadro com popup: no PSP vale trocar tamanho por
# velocidade só nesse arquivo (o resto fica com -Os).
if(PSP)
    set_source_files_properties(src/nt_pixel.c PROPERTIES COMPILE_OPTIONS "-O2")
endif()

# A regra de ouro (nenhum header do pspsdk em core/) é verificada pelo teste
# core_no_pspsdk em tests/CMakeLists.txt.
