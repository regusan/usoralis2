add_library(usoralis-pico STATIC src/Display.cpp)
target_include_directories(usoralis-pico PUBLIC include)
target_link_libraries(usoralis-pico PUBLIC usoralis-pixel-formats pico_stdlib hardware_spi hardware_dma hardware_pio hardware_clocks)
pico_generate_pio_header(usoralis-pico ${CMAKE_CURRENT_LIST_DIR}/src/LcdTx.pio)
