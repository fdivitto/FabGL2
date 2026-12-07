# FabGL2 app: GraphicalUserInterface
cmake_minimum_required(VERSION 3.22)

# FabGL2 comes from main/idf_component.yml (the local component of this repository, or the ESP Component Registry)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
idf_build_set_property(MINIMAL_BUILD ON)
project(GraphicalUserInterface)
