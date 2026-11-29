# Install the matching Windows runtime without executing windeployqt.exe on Linux.
get_filename_component(qt_prefix "${Qt6_DIR}/../../.." ABSOLUTE)
foreach(module Core Gui Widgets Concurrent)
    install(FILES "$<TARGET_FILE:Qt6::${module}>" DESTINATION bin)
endforeach()
install(FILES "${qt_prefix}/plugins/platforms/qwindows.dll" DESTINATION bin/platforms)
foreach(dll libgcc_s_seh-1.dll libstdc++-6.dll libwinpthread-1.dll)
    execute_process(COMMAND "${CMAKE_CXX_COMPILER}" "-print-file-name=${dll}"
        OUTPUT_VARIABLE runtime OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    if(NOT EXISTS "${runtime}")
        message(FATAL_ERROR "Missing MinGW runtime: ${dll}")
    endif()
    install(FILES "${runtime}" DESTINATION bin)
endforeach()
