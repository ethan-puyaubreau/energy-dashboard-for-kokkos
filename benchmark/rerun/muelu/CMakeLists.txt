# Builds the unmodified scaling driver of MueLu against an installed Trilinos.
# benchmark/rerun/build.sh gives the options.
cmake_minimum_required(VERSION 3.23)
project(muelu_driver CXX)

find_package(MPI REQUIRED)
find_package(Trilinos REQUIRED COMPONENTS MueLu Belos Galeri Xpetra Ifpack2 Tpetra)
if(NOT Trilinos_VERSION VERSION_EQUAL 17.2.1)
  message(WARNING "Trilinos ${Trilinos_VERSION} found, the published runs use 17.2.1")
endif()

set(MUELU_TEST ${TRILINOS_SRC}/packages/muelu/test)
add_executable(MueLu_Driver ${MUELU_TEST}/scaling/Driver.cpp)
target_include_directories(MueLu_Driver PRIVATE ${MUELU_TEST}/scaling ${MUELU_TEST}/unit_tests)
target_link_libraries(MueLu_Driver PRIVATE Trilinos::all_selected_libs MPI::MPI_CXX)
