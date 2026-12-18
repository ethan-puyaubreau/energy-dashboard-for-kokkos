cmake_minimum_required(VERSION 3.18)
project(energy_dashboard_connector LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Threads REQUIRED)

set(ENERGY_CONNECTOR_BACKEND nvml CACHE STRING "Library that reads the GPU: nvml, amdsmi or level_zero")
set_property(CACHE ENERGY_CONNECTOR_BACKEND PROPERTY STRINGS nvml amdsmi level_zero)

# Build against stubs of the vendor libraries that simulate several GPUs, for CI machines
# without a GPU. ENERGY_CONNECTOR_NVML_STUB is the name of this option up to 0.4.0.
option(ENERGY_CONNECTOR_STUB "Build against the stubs in test/ (CI only)" ${ENERGY_CONNECTOR_NVML_STUB})

if(ENERGY_CONNECTOR_BACKEND STREQUAL "nvml")
  set(runtime cuda)
elseif(ENERGY_CONNECTOR_BACKEND STREQUAL "amdsmi")
  set(runtime hip)
elseif(NOT ENERGY_CONNECTOR_BACKEND STREQUAL "level_zero")
  message(FATAL_ERROR "ENERGY_CONNECTOR_BACKEND is '${ENERGY_CONNECTOR_BACKEND}', expected nvml, amdsmi or level_zero")
endif()

add_library(energy_dashboard_connector SHARED
  kp_energy_profiler.cpp sensor_${ENERGY_CONNECTOR_BACKEND}.cpp)
target_link_libraries(energy_dashboard_connector PRIVATE ${CMAKE_DL_LIBS} Threads::Threads)

if(ENERGY_CONNECTOR_STUB)
  add_library(sensor_stub SHARED test/${ENERGY_CONNECTOR_BACKEND}_stub.cpp)
  target_include_directories(sensor_stub PUBLIC test)
  target_link_libraries(energy_dashboard_connector PRIVATE sensor_stub)

  add_executable(connector_smoke test/smoke.cpp)
  target_link_libraries(connector_smoke PRIVATE ${CMAKE_DL_LIBS})
  # The smoke test has the GPU runtime loaded, like a Kokkos application.
  if(runtime)
    add_library(runtime_stub SHARED test/${runtime}_stub.cpp)
    if(runtime STREQUAL "cuda")
      set_target_properties(runtime_stub PROPERTIES OUTPUT_NAME cuda SOVERSION 1)
    endif()
    target_link_options(connector_smoke PRIVATE -Wl,--no-as-needed)
    target_link_libraries(connector_smoke PRIVATE runtime_stub)
  endif()

  enable_testing()
  add_test(NAME connector COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/test/check.sh
           $<TARGET_FILE:connector_smoke> $<TARGET_FILE:energy_dashboard_connector>
           ${ENERGY_CONNECTOR_BACKEND})
elseif(ENERGY_CONNECTOR_BACKEND STREQUAL "nvml")
  find_package(CUDAToolkit REQUIRED)
  target_link_libraries(energy_dashboard_connector PRIVATE CUDA::nvml)
elseif(ENERGY_CONNECTOR_BACKEND STREQUAL "amdsmi")
  find_package(amd_smi CONFIG REQUIRED)
  target_link_libraries(energy_dashboard_connector PRIVATE amd_smi)
else()
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(LEVEL_ZERO REQUIRED IMPORTED_TARGET level-zero)
  target_link_libraries(energy_dashboard_connector PRIVATE PkgConfig::LEVEL_ZERO)
endif()
