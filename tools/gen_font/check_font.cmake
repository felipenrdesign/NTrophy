# Regenera o atlas em OUT e compara com o arquivo versionado REF.
execute_process(COMMAND ${GEN} ${OUT} ${ARGS} RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "gen_font falhou (${rc})")
endif()
execute_process(COMMAND ${CMAKE_COMMAND} -E compare_files ${OUT} ${REF} RESULT_VARIABLE diff)
if(NOT diff EQUAL 0)
    message(FATAL_ERROR "core/src/nt_font_data.c está desatualizado. "
                        "Rode: cmake --build build-host --target update_font")
endif()
