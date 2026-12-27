cmake_minimum_required(VERSION 4.3.3)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(CMAKE_VERSION VERSION_LESS 4.4)
  set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
elseif(CMAKE_VERSION VERSION_GREATER_EQUAL 4.4)
  set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "f35a9ac6-8463-4d38-8eec-5d6008153e7d")
endif()
set(CMAKE_CXX_MODULE_STD 1)

project(
  SerialXML
  VERSION 1.0.4
  LANGUAGES CXX)

option(BUILD_TESTS "Enable building of tests" OFF)
option(BUILD_EXAMPLES "Enable building of examples" ${PROJECT_IS_TOP_LEVEL})
option(BUILD_BENCHMARKS "Enable building of benchmarks" ${PROJECT_IS_TOP_LEVEL})

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

if(BUILD_TESTS)
  include(CTest)
  enable_testing()
endif()

# Library

add_library(serial_xml STATIC)
target_compile_features(serial_xml PUBLIC cxx_std_26)
add_library(serial_xml::serial_xml ALIAS serial_xml)
target_compile_options(serial_xml PUBLIC
  $<$<CXX_COMPILER_ID:GNU>:-freflection>
  $<$<CXX_COMPILER_ID:Clang>:-freflection-latest>)
# GCC can ICE when lazily loading consteval definitions across partitions.
target_compile_options(serial_xml PUBLIC $<$<CXX_COMPILER_ID:GNU>:-fno-module-lazy>)
target_sources(
  serial_xml
  PUBLIC FILE_SET
         modules
         TYPE
         CXX_MODULES
         BASE_DIRS
         "${CMAKE_CURRENT_SOURCE_DIR}/include/serial_xml"
         FILES
         "include/serial_xml/serial_xml.cxx"
         "include/serial_xml/core/validation.cxx"
         "include/serial_xml/core/annotations.cxx"
         "include/serial_xml/serialization/formatting.cxx"
         "include/serial_xml/core/reflection.cxx"
         "include/serial_xml/core/metadata.cxx"
         "include/serial_xml/serialization/escaping.cxx"
         "include/serial_xml/serialization/attributes.cxx"
         "include/serial_xml/serialization/containers.cxx"
         "include/serial_xml/serialization/writer.cxx"
         "include/serial_xml/core/errors.cxx"
         "include/serial_xml/deserialization/conversion.cxx"
         "include/serial_xml/deserialization/nodes.cxx"
         "include/serial_xml/deserialization/parser.cxx"
         "include/serial_xml/deserialization/reader.cxx"
         "include/serial_xml/serialization/prettify.cxx")
target_include_directories(
  serial_xml PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
                    $<INSTALL_INTERFACE:include>)

# Installation configuration

install(
  TARGETS serial_xml
  EXPORT serial_xml_targets
  FILE_SET modules
  DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/serial_xml
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  INCLUDES
  DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

set(SerialXML_INSTALL_CMAKEDIR "${CMAKE_INSTALL_LIBDIR}/cmake/SerialXML")

configure_package_config_file(
  "${CMAKE_CURRENT_SOURCE_DIR}/cmake/SerialXMLConfig.cmake.in"
  "${CMAKE_CURRENT_BINARY_DIR}/SerialXMLConfig.cmake"
  INSTALL_DESTINATION "${SerialXML_INSTALL_CMAKEDIR}")

write_basic_package_version_file(
  "${CMAKE_CURRENT_BINARY_DIR}/SerialXMLConfigVersion.cmake"
  VERSION "${PROJECT_VERSION}"
  COMPATIBILITY SameMajorVersion)

install(
  EXPORT serial_xml_targets
  NAMESPACE serial_xml::
  DESTINATION "${SerialXML_INSTALL_CMAKEDIR}")

install(FILES "${CMAKE_CURRENT_BINARY_DIR}/SerialXMLConfig.cmake"
              "${CMAKE_CURRENT_BINARY_DIR}/SerialXMLConfigVersion.cmake"
        DESTINATION "${SerialXML_INSTALL_CMAKEDIR}")

if(BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()

if(BUILD_TESTS)
  add_subdirectory(tests)
endif()

if(BUILD_BENCHMARKS)
  add_subdirectory(benchmarks)
endif()
