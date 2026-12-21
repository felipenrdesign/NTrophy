# Falha o build se FILE passar de MAX_BYTES.
#   cmake -DFILE=<arquivo> -DMAX_BYTES=<n> -P CheckSize.cmake
file(SIZE "${FILE}" size)
math(EXPR kb "${size} / 1024")
if(size GREATER MAX_BYTES)
    message(FATAL_ERROR "${FILE}: ${size} bytes, acima do limite de ${MAX_BYTES}")
endif()
message(STATUS "${FILE}: ${size} bytes (${kb} KB), limite ${MAX_BYTES}")
