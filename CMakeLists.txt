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

add_executable(NPSA main.cpp)
target_link_libraries(NPSA PRIVATE npsa_core)

add_executable(NPSA_dataset_generator src/dataset_generator.cpp)
target_link_libraries(NPSA_dataset_generator PRIVATE npsa_core)

include(CTest)
if(BUILD_TESTING)
    add_executable(npsa_tests tests/test_main.cpp)
    target_link_libraries(npsa_tests PRIVATE npsa_core)
    add_test(NAME npsa_tests COMMAND npsa_tests)
    add_test(NAME rolling_experiment COMMAND NPSA --dynamic --runs 1 --seed 20261207
             --output "${CMAKE_CURRENT_BINARY_DIR}/rolling-test")
endif()
