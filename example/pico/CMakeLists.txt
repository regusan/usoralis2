function(add_pico_demo name)
    add_executable(${name} main.cpp CpuMemory.cpp DisplayBench.cpp GraphicsBench.cpp)
    target_compile_definitions(${name} PRIVATE PICO_STACK_SIZE=0x1000)
    target_link_libraries(${name} PRIVATE usoralis usoralis-pico hardware_clocks hardware_vreg hardware_watchdog)
    target_include_directories(${name} PRIVATE ../assets)
    pico_enable_stdio_usb(${name} 1)
    pico_enable_stdio_uart(${name} 0)
    pico_add_extra_outputs(${name})
endfunction()
add_pico_demo(usoralis-pico-demo)
target_compile_definitions(usoralis-pico-demo PRIVATE USORALIS_EXTREME_CLOCK)
add_pico_demo(usoralis-pico-demo-stock)

# ベンチマークのフレームバッファやオーバークロック設定は使用しない。
add_executable(usoralis-pico-triangle Triangle.cpp)
target_compile_definitions(usoralis-pico-triangle PRIVATE PICO_STACK_SIZE=0x1000)
target_link_libraries(usoralis-pico-triangle PRIVATE sample-triangle usoralis-pico)
pico_add_extra_outputs(usoralis-pico-triangle)

if(PICO_PLATFORM MATCHES "^rp2350")
    include(SampleStack.cmake)
endif()

# 独立したUF2のため、各実行時に他のサンプル用のメモリを確保しない。
function(add_pico_sample name)
    add_executable(${name} ${ARGN})
    if(DEFINED sample_stack_linker)
        target_compile_definitions(${name} PRIVATE PICO_STACK_SIZE=0x2000)
        pico_set_linker_script(${name} "${sample_stack_linker}")
    else()
        target_compile_definitions(${name} PRIVATE PICO_STACK_SIZE=0x1000)
    endif()
    target_include_directories(${name} PRIVATE ..)
    target_link_libraries(${name} PRIVATE usoralis usoralis-pico)
    pico_add_extra_outputs(${name})
endfunction()

foreach(mode IN ITEMS texture packed arm)
    add_pico_sample(usoralis-pico-${mode} Vertex.cpp ../samples/vertex/Vertex.cpp)
    string(TOUPPER "${mode}" define)
    target_compile_definitions(usoralis-pico-${mode} PRIVATE SAMPLE_VERTEX_${define})
endforeach()

foreach(mode IN ITEMS wire d16)
    add_pico_sample(usoralis-pico-${mode} Probes.cpp ../samples/probes/Probes.cpp)
    string(TOUPPER "${mode}" define)
    target_compile_definitions(usoralis-pico-${mode} PRIVATE SAMPLE_PROBE_${define})
endforeach()

foreach(mode IN ITEMS minimap shadow portal)
    add_pico_sample(usoralis-pico-${mode} Layout.cpp ../samples/layout/Geometry.cpp)
    string(TOUPPER "${mode}" define)
    target_compile_definitions(usoralis-pico-${mode} PRIVATE SAMPLE_LAYOUT_${define})
endforeach()

add_pico_sample(usoralis-pico-deferred Deferred.cpp)
target_link_libraries(usoralis-pico-deferred PRIVATE sample-deferred)

add_pico_sample(usoralis-pico-tile Tile.cpp ../samples/tile/Scene.cpp)
add_pico_sample(usoralis-pico-tile-deferred TileDeferred.cpp ../samples/tile/Scene.cpp)
add_pico_sample(usoralis-pico-hiz HiZ.cpp ../samples/hiz/Pyramid.cpp)
add_pico_sample(usoralis-pico-depth-cutout DepthCutout.cpp ../samples/depth_cutout/Layers.cpp)

add_pico_sample(usoralis-pico-mesh Mesh.cpp ../samples/mesh/MeshScene.cpp)
add_pico_sample(usoralis-pico-bunny Bunny.cpp)
target_include_directories(usoralis-pico-bunny PRIVATE ../assets)

add_pico_sample(usoralis-pico-courtyard Courtyard.cpp ../samples/courtyard/Geometry.cpp
    ../samples/courtyard/OffshorePlatforms.cpp ../samples/courtyard/CargoMachinery.cpp
    ../samples/courtyard/Outposts.cpp ../samples/courtyard/StructureSurface.cpp
    ../samples/courtyard/OutpostSurface.cpp ../samples/courtyard/WaterSurface.cpp)
add_pico_sample(usoralis-pico-octopus Octopus.cpp ../samples/octopus/Octopus.cpp
    ../samples/octopus/OctopusMesh.cpp ../samples/octopus/OctopusMotion.cpp)
add_pico_sample(usoralis-pico-ibl Ibl.cpp ../samples/ibl/IblAssets.cpp)
add_pico_sample(usoralis-pico-decal Composition.cpp)
target_compile_definitions(usoralis-pico-decal PRIVATE SAMPLE_COMPOSITION_DECAL)
add_pico_sample(usoralis-pico-transparency Composition.cpp)
add_pico_sample(usoralis-pico-screen-space ScreenSpace.cpp ../samples/screen_space/ScreenSpaceAssets.cpp)
