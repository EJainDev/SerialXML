include(FetchContent)

# AnnoTest also fetches SerialXML. Reserve its dependency name first and
# skip add_subdirectory because the parent already defines serial_xml.
FetchContent_Declare(
  serial_xml
  SOURCE_DIR "${PROJECT_SOURCE_DIR}"
  SOURCE_SUBDIR "skip-already-defined-serial-xml")

block()
  set(BUILD_TESTS OFF)
  set(BUILD_EXAMPLES OFF)
  set(BUILD_BENCHMARKS OFF)
  FetchContent_Declare(
    annotest
    GIT_REPOSITORY https://github.com/EJainDev/AnnoTest.git
    GIT_TAG df0a4ce204bbbac55bdb1d2d94b9b027c9ebf9f3 # v1.0.1 candidate
    EXCLUDE_FROM_ALL)
  FetchContent_MakeAvailable(annotest)
endblock()

add_executable(serial_xml_tests test_serial_xml.cpp)
target_link_libraries(serial_xml_tests PRIVATE serial_xml::serial_xml
                                               annotest::annotest)
annotest_discover_tests(serial_xml_tests)
