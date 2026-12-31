# linker.lf puts the synthesizer in IRAM
idf_component_register(SRC_DIRS "."
                       INCLUDE_DIRS "."
                       REQUIRES fabgl
                       LDFRAGMENTS linker.lf)
