cmake_minimum_required(VERSION 3.16)
project(cpp_backtest LANGUAGES CXX)

option(BACKTEST_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(BACKTEST_WERROR "Treat compiler warnings as errors" OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
  add_compile_options(/W4 $<$<BOOL:${BACKTEST_WERROR}>:/WX>)
else()
  add_compile_options(-Wall -Wextra -Wpedantic -Wshadow -Wconversion
                      $<$<BOOL:${BACKTEST_WERROR}>:-Werror>)
endif()

if(BACKTEST_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

# Everything except main(), so the program, tests and benchmark share one build of it.
add_library(backtest STATIC
  src/backtester.cpp
  src/data_source.cpp
  src/metrics.cpp
  src/options.cpp
  src/report.cpp
  src/simulator.cpp
  src/timestamp.cpp
  strategies/ctm_strategy_simple.cpp
  strategies/example_sma_strategy.cpp
  strategies/one_point_oh_strategy.cpp
  strategies/orb_strategy.cpp
)
target_include_directories(backtest PUBLIC include strategies src)

add_executable(backtester src/main.cpp)
target_link_libraries(backtester PRIVATE backtest)

add_executable(benchmark bench/benchmark.cpp)
target_link_libraries(benchmark PRIVATE backtest)

enable_testing()

add_executable(unit_tests
  tests/main.cpp
  tests/test_backtester.cpp
  tests/test_data_source.cpp
  tests/test_metrics.cpp
  tests/test_options.cpp
  tests/test_report.cpp
  tests/test_simulator.cpp
  tests/test_strategies.cpp
  tests/test_timestamp.cpp
)
target_include_directories(unit_tests SYSTEM PRIVATE third_party)
target_link_libraries(unit_tests PRIVATE backtest)
add_test(NAME unit_tests COMMAND unit_tests)

# Run the real program on the sample data once per strategy.
foreach(strategy sma_crossover ctm orb one_point_oh)
  add_test(
    NAME run_${strategy}
    COMMAND backtester --strategy ${strategy} --bar 15m
            --data ${CMAKE_CURRENT_SOURCE_DIR}/data/sample_ohlc.csv
            --reports-dir ${CMAKE_CURRENT_BINARY_DIR}/reports_${strategy}
  )
endforeach()
