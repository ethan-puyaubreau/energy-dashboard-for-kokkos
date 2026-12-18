cmake_minimum_required(VERSION 3.18)
project(energy_dashboard_connector LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Threads REQUIRED)

# Build against stubs of NVML and of the CUDA driver that simulate three GPUs, for CI
# machines without a GPU.
option(ENERGY_CONNECTOR_NVML_STUB "Build against the stubs in test/ (CI only)" OFF)

add_library(energy_dashboard_connector SHARED kp_energy_profiler.cpp sensor_nvml.cpp)
target_link_libraries(energy_dashboard_connector PRIVATE ${CMAKE_DL_LIBS})

if(ENERGY_CONNECTOR_NVML_STUB)
  add_library(nvml_stub SHARED test/nvml_stub.cpp)
  target_include_directories(nvml_stub PUBLIC test)
  target_link_libraries(energy_dashboard_connector PRIVATE nvml_stub Threads::Threads)

  add_executable(connector_smoke test/smoke.cpp)
  # The smoke test has the CUDA driver loaded, like a Kokkos application.
  add_library(cuda_stub SHARED test/cuda_stub.cpp)
  set_target_properties(cuda_stub PROPERTIES OUTPUT_NAME cuda SOVERSION 1)
  target_link_options(connector_smoke PRIVATE -Wl,--no-as-needed)
  target_link_libraries(connector_smoke PRIVATE cuda_stub ${CMAKE_DL_LIBS})

  enable_testing()
  add_test(NAME connector COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/test/check.sh
           $<TARGET_FILE:connector_smoke> $<TARGET_FILE:energy_dashboard_connector>)
else()
  find_package(CUDAToolkit REQUIRED)
  target_link_libraries(energy_dashboard_connector PRIVATE CUDA::nvml Threads::Threads)
endif()
