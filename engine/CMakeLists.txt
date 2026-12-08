# The Vates IV engine. Plain C++17, no JUCE, no plugin code: what is stored (Types), editing (Edit) and playing
# (Engine). Later plugins can reuse this folder.

add_library(vates_engine STATIC
    src/State.cpp
    src/Factory.cpp
    src/Edit.cpp
    src/Engine.cpp
)

target_include_directories(vates_engine PUBLIC include)
target_compile_features(vates_engine PUBLIC cxx_std_17)

if(VATES_BUILD_TESTS)
    add_executable(vates_engine_test tests/engine_test.cpp)
    target_link_libraries(vates_engine_test PRIVATE vates_engine)
    add_test(NAME engine COMMAND vates_engine_test)
endif()
