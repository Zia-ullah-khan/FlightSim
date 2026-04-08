cmake_minimum_required(VERSION 3.10)
project(FlightSim)

set(CMAKE_CXX_STANDARD 17)

set(MSFS_SDK "C:\\MSFS SDK\\SimConnect SDK")

include_directories(${MSFS_SDK}/Include includes)
add_executable(FlightSim
    main.cpp
    src/pfd_app.cpp
    src/nav_display.cpp
    src/ecam_display.cpp
)


set(SIMCONNECT_DLL "${MSFS_SDK}/lib/SimConnect.dll")

add_custom_command(TARGET FlightSim POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${SIMCONNECT_DLL}"
        "$<TARGET_FILE_DIR:FlightSim>"
    COMMENT "Copying SimConnect.dll to build directory..."
)

target_link_libraries(FlightSim ${MSFS_SDK}/Lib/SimConnect.lib shlwapi.lib user32.lib Ws2_32.lib)