# Núcleo portável: C11, sem headers do pspsdk. Compilado para host e para PSP.
add_library(nt_core STATIC
    src/nt_crc32.c
    src/nt_font.c
    src/nt_font_data.c
    src/nt_journal.c
    src/nt_overlay.c
    src/nt_pixel.c
    src/nt_platform.c
    src/nt_popup.c
    src/nt_store.c
    src/nt_trophy.c
)
target_include_directories(nt_core PUBLIC include)
target_compile_features(nt_core PUBLIC c_std_11)
set_target_properties(nt_core PROPERTIES C_EXTENSIONS OFF)
target_compile_options(nt_core PRIVATE ${NT_WARNINGS})

# A mistura roda a cada quadro com popup: no PSP vale trocar tamanho por
# velocidade só nesse arquivo (o resto fica com -Os).
if(PSP)
    set_source_files_properties(src/nt_pixel.c PROPERTIES COMPILE_OPTIONS "-O2")
endif()

# A regra de ouro (nenhum header do pspsdk em core/) é verificada pelo teste
# core_no_pspsdk em tests/CMakeLists.txt.
