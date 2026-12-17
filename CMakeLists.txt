cmake_minimum_required(VERSION 3.20)
project(NPSA LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(npsa_core
    src/algorithm/NPSA.cpp
    src/evaluator/ScheduleEvaluator.cpp
    src/experiment/ExperimentRunner.cpp
    src/initializer/GAInitializer.cpp
    src/initializer/GreedyInitializer.cpp
    src/operator/NeighborhoodOperator.cpp
    src/scheduler/RollingScheduler.cpp
    src/utils/DataGenerator.cpp
    src/utils/ResultWriter.cpp
)
target_include_directories(npsa_core PUBLIC include)

add_executable(NPSA apps/experiment/main.cpp)
target_include_directories(NPSA PRIVATE apps)
target_link_libraries(NPSA PRIVATE npsa_core)

add_executable(NPSA_orthogonal apps/orthogonal/main.cpp)
target_link_libraries(NPSA_orthogonal PRIVATE npsa_core)
if(MINGW)
    target_link_options(NPSA_orthogonal PRIVATE -static)
endif()
install(TARGETS NPSA_orthogonal RUNTIME DESTINATION .)

add_executable(NPSA_dataset_generator apps/dataset/main.cpp)
target_include_directories(NPSA_dataset_generator PRIVATE apps)
target_link_libraries(NPSA_dataset_generator PRIVATE npsa_core)

if(WIN32)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS apps/demo/index.html)
    file(READ apps/demo/index.html DEMO_HTML)
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/DemoPage.h"
        CONTENT "constexpr char kDemoPage[] = R\"demo(${DEMO_HTML})demo\";\n")
    add_executable(NPSA_Demo WIN32 apps/demo/main.cpp)
    target_include_directories(NPSA_Demo PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(NPSA_Demo PRIVATE npsa_core ws2_32 shell32)
    if(MINGW)
        target_link_options(NPSA_Demo PRIVATE -static)
    endif()
    install(TARGETS NPSA_Demo RUNTIME DESTINATION .)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(npsa_tests tests/test_main.cpp)
    target_link_libraries(npsa_tests PRIVATE npsa_core)
    add_test(NAME npsa_tests COMMAND npsa_tests)
    add_test(NAME rolling_experiment COMMAND NPSA --runs 1 --seed 20261207
             --output "${CMAKE_CURRENT_BINARY_DIR}/rolling-test")
    add_test(NAME rolling_stress COMMAND NPSA --dynamic --orders 90 --runs 1 --seed 20261207
             --output "${CMAKE_CURRENT_BINARY_DIR}/stress-test")
    find_package(Python3 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME policy_comparison COMMAND NPSA --compare --orders 90 --runs 1 --seed 20261207
                 --output "${CMAKE_CURRENT_BINARY_DIR}/stress-test")
        add_test(NAME extended_experiment COMMAND NPSA --extended --runs 1
                 --output "${CMAKE_CURRENT_BINARY_DIR}/rolling-test")
        add_test(NAME static_experiment COMMAND NPSA --static --runs 1
                 --output "${CMAKE_CURRENT_BINARY_DIR}/static-test")
        add_test(NAME conflicting_modes COMMAND NPSA --static --compare --runs 1
                 --output "${CMAKE_CURRENT_BINARY_DIR}/invalid-test")
        set_tests_properties(conflicting_modes PROPERTIES WILL_FAIL TRUE)
        add_test(NAME orthogonal_runner COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_orthogonal.py" "$<TARGET_FILE:NPSA_orthogonal>")
        add_test(NAME rolling_dataset COMMAND NPSA_dataset_generator --dynamic --orders 90
                 --count 1 --seed 20261207 --output "${CMAKE_CURRENT_BINARY_DIR}/dataset-test")
        set_tests_properties(rolling_experiment rolling_stress rolling_dataset policy_comparison
            extended_experiment static_experiment PROPERTIES FIXTURES_SETUP rolling_csv)
        add_test(NAME rolling_results COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/verify.py" "${CMAKE_CURRENT_BINARY_DIR}")
        set_tests_properties(rolling_results PROPERTIES FIXTURES_REQUIRED rolling_csv)
        if(WIN32)
            add_test(NAME interactive_demo COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_server.py" "$<TARGET_FILE:NPSA_Demo>")
        endif()
    endif()
endif()
