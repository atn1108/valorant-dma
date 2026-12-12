cmake_minimum_required(VERSION 3.20)
project(valorant_dma LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Point at a MemProcFS release: https://github.com/ufrisk/MemProcFS/releases
set(MEMPROC_DIR "${CMAKE_SOURCE_DIR}/vendor/memprocfs" CACHE PATH "MemProcFS root")

add_executable(val_dma
    src/main.cpp
    src/game.cpp
)

target_include_directories(val_dma SYSTEM PRIVATE
    ${MEMPROC_DIR}
    ${MEMPROC_DIR}/vmm)

target_link_directories(val_dma PRIVATE
    ${MEMPROC_DIR}
    ${MEMPROC_DIR}/vmm)
target_link_libraries(val_dma PRIVATE vmm leechcore d2d1 dwrite user32 winmm)
target_compile_options(val_dma PRIVATE /W4 /permissive- /utf-8)

add_custom_command(TARGET val_dma POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${MEMPROC_DIR}/vmm.dll
        ${MEMPROC_DIR}/leechcore.dll
        $<TARGET_FILE_DIR:val_dma>
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${MEMPROC_DIR}/FTD3XX.dll
        ${MEMPROC_DIR}/FTD3XXWU.dll
        $<TARGET_FILE_DIR:val_dma>)
