add_executable(plota-server main.cpp)
target_link_libraries(plota-server PRIVATE plota_core)
set_target_properties(plota-server PROPERTIES WIN32_EXECUTABLE OFF MACOSX_BUNDLE OFF)

install(TARGETS plota-server RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
