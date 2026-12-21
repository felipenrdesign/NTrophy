# Falha se algum arquivo de core/ incluir header do pspsdk ou do ARK
# (regra de ouro, ESPECIFICACAO.md seção 5). Uso:
#   cmake -DCORE_DIR=<caminho de core/> -P check_core_portable.cmake
if(NOT CORE_DIR)
    message(FATAL_ERROR "CORE_DIR não definido")
endif()

file(GLOB_RECURSE sources "${CORE_DIR}/*.c" "${CORE_DIR}/*.h")
set(bad "")
foreach(f IN LISTS sources)
    file(STRINGS "${f}" lines REGEX "^[ \t]*#[ \t]*include[ \t]*[<\"](psp|systemctrl|kubridge|pspsdk)")
    if(lines)
        list(APPEND bad "${f}: ${lines}")
    endif()
endforeach()

if(bad)
    string(REPLACE ";" "\n" bad_txt "${bad}")
    message(FATAL_ERROR "core/ inclui headers do PSP:\n${bad_txt}")
endif()
list(LENGTH sources n)
message(STATUS "core/ portável: ${n} arquivos verificados")
