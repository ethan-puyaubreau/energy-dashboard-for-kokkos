cmake_minimum_required(VERSION 3.16)
project(energy-bench CXX)

find_package(Kokkos REQUIRED)

add_executable(energy_bench energy_bench.cpp)
target_link_libraries(energy_bench PRIVATE Kokkos::kokkos)
target_compile_features(energy_bench PRIVATE cxx_std_20)

add_executable(duration_sweep duration_sweep.cpp)
target_link_libraries(duration_sweep PRIVATE Kokkos::kokkos)
target_compile_features(duration_sweep PRIVATE cxx_std_20)

# Reads the NVML energy counter, so it needs the CUDA toolkit.
find_package(CUDAToolkit QUIET)
if(TARGET CUDA::nvml)
  add_executable(fence_cost fence_cost.cpp)
  target_link_libraries(fence_cost PRIVATE Kokkos::kokkos CUDA::nvml)
  target_compile_features(fence_cost PRIVATE cxx_std_20)
endif()
