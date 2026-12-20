# 単コアで走る描画サンプルは、隣接する2つのscratchバンクをコア0の
# 8 KiBスタックに使う。コア1スタックの割り付けはリンカが拒否する。
set(sample_stack_sdk_script "${PICO_SDK_PATH}/src/rp2_common/pico_crt0/rp2350/memmap_default.ld")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${sample_stack_sdk_script}")
file(READ "${sample_stack_sdk_script}" sample_stack_script)
set(sample_stack_memory [=[    SCRATCH_X(rwx) : ORIGIN = 0x20080000, LENGTH = 4k
    SCRATCH_Y(rwx) : ORIGIN = 0x20081000, LENGTH = 4k]=])
set(sample_stack_main_core [=[    SCRATCH_X(rwx) : ORIGIN = 0x20080000, LENGTH = 0k
    SCRATCH_Y(rwx) : ORIGIN = 0x20080000, LENGTH = 8k]=])
string(FIND "${sample_stack_script}" "${sample_stack_memory}" sample_stack_match)
if(sample_stack_match EQUAL -1)
    message(FATAL_ERROR "The RP2350 linker script has an unexpected scratch RAM layout")
endif()
string(REPLACE "${sample_stack_memory}" "${sample_stack_main_core}" sample_stack_script "${sample_stack_script}")
set(sample_stack_linker "${CMAKE_CURRENT_BINARY_DIR}/sample_stack.ld")
file(CONFIGURE OUTPUT "${sample_stack_linker}" CONTENT "${sample_stack_script}" @ONLY)
