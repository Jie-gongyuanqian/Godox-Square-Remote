cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(sr_txinit_probe)
# esp-dsp C fallbacks (dsps_bit_rev_fc32_ansi) at -O2; asm kernels unaffected. Harmless for default build.
idf_component_get_property(dsp_lib esp-dsp COMPONENT_LIB)
target_compile_options(${dsp_lib} PRIVATE -O2 -ffp-contract=off)
