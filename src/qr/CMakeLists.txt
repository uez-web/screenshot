cmake_minimum_required(VERSION 3.21)
project(VeilShotQR LANGUAGES C CXX)

if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
include(FetchContent)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "")
set(ZXING_LINK_CPP_STATICALLY ON CACHE BOOL "")
set(ZXING_WRITERS OFF CACHE STRING "")
set(ZXING_EXAMPLES OFF CACHE BOOL "")
set(ZXING_C_API OFF CACHE BOOL "")
foreach(format 1D AZTEC DATAMATRIX MAXICODE PDF417)
    set(ZXING_ENABLE_${format} OFF CACHE BOOL "")
endforeach()
FetchContent_Declare(zxing
    URL https://codeload.github.com/zxing-cpp/zxing-cpp/zip/refs/tags/v3.2.1
    URL_HASH SHA256=22de54acf5b9e47e20ae5b0510fb2da95f5fa45200f26ca38e4f4967da839253)
FetchContent_MakeAvailable(zxing)

add_executable(veilshot-qr decoder.cpp)
target_compile_features(veilshot-qr PRIVATE cxx_std_20)
target_compile_definitions(veilshot-qr PRIVATE NOMINMAX)
target_link_libraries(veilshot-qr PRIVATE ZXing::ZXing)
set_target_properties(veilshot-qr PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${VEILSHOT_OFFLINE_DIR}")
add_custom_command(TARGET veilshot-qr POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${zxing_SOURCE_DIR}/LICENSE" "$<TARGET_FILE_DIR:veilshot-qr>/ZXing-LICENSE.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/libzueci-LICENSE.txt" "$<TARGET_FILE_DIR:veilshot-qr>/libzueci-LICENSE.txt"
    VERBATIM)
