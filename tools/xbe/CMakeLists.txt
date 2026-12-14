# retricky_xbe: reads the layout of Xbox executables (docs/phase0/04, stage 4).

add_library(retricky_xbe
    src/xbe_file.cpp)

add_library(retricky::xbe ALIAS retricky_xbe)

target_include_directories(retricky_xbe PUBLIC include)

retricky_set_warnings(retricky_xbe)
