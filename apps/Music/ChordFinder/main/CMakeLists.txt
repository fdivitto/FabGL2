idf_component_register(SRC_DIRS "."
                       INCLUDE_DIRS "."
                       REQUIRES fabgl)

# the C library of ESP-IDF 6.1.1 writes one byte out of the buffer of a file when fwrite() fills it exactly and fprintf() or
# fputc() follows (the heap is damaged: restart while exporting). GCC turns fprintf() of a constant text into fwrite(): not here
set_source_files_properties(song.cpp PROPERTIES COMPILE_OPTIONS "-fno-builtin-fprintf")
