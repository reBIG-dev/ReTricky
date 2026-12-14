# rtinstall: command-line front end for the install pipeline (docs/phase0/04, section 2).

add_executable(rtinstall main.cpp)
target_link_libraries(rtinstall PRIVATE retricky::iso retricky::xbe)
retricky_set_warnings(rtinstall)
