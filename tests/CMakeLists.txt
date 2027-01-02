cmake_minimum_required(VERSION 3.9...3.12) # see ../CMakeLists.txt for why
add_executable(test1Formatted test1.c parse_flags.c parse_flags.h)
target_compile_definitions(test1Formatted PRIVATE TEST_FORMATTED=1)
target_link_libraries(test1Formatted PRIVATE ${PROJECT_NAME})

add_executable(test2Formatted test2.c parse_flags.c parse_flags.h)
target_compile_definitions(test2Formatted PRIVATE TEST_FORMATTED=1)
target_link_libraries(test2Formatted PRIVATE ${PROJECT_NAME})

# https://cmake.org/cmake/help/v3.0/command/add_test.html
# https://pabloariasal.github.io/2018/02/19/its-time-to-do-cmake-right/

include_directories(PUBLIC ${CMAKE_SOURCE_DIR})

set(ALL_TEST_NAMES
    test1
    test2
    test4
    testReplaceExisting
    test_cast
    test_charcase
    test_compare
    test_deep_copy
    test_deep_nesting
    test_double_serializer
    test_embedded_nul
    test_float
    test_int_add
    test_int_get
    test_locale
    test_null
    test_object_add_failure
    test_object_churn
    test_parse
    test_parse_int64
    test_printbuf
    test_set_serializer
    test_set_value
    test_table_resize
    test_strerror
    test_util_file
    test_visit
    test_object_iterator)

# test_tokener_oom and test_serialize_oom replace the C runtime allocator to
# inject allocation failures; only build them where that is reliable (not
# Windows, not macOS).
if (NOT WIN32 AND NOT APPLE)
    set(ALL_TEST_NAMES ${ALL_TEST_NAMES} test_tokener_oom test_serialize_oom)
endif()

if (UNIX)
    find_package(Threads)
    if (CMAKE_USE_PTHREADS_INIT)
        set(ALL_TEST_NAMES ${ALL_TEST_NAMES} test_util_file_cloexec)
    endif()
endif()

set(NOBUILD_TEST_NAMES 
    shellcheck
   )
if (UNIX)
  find_program(JSON_C_BASH_EXECUTABLE bash)
  if (JSON_C_BASH_EXECUTABLE)
    add_test(NAME test_cmake_configure COMMAND /bin/sh
      ${PROJECT_SOURCE_DIR}/tests/test_cmake_configure.test
      "${JSON_C_BASH_EXECUTABLE}")
  endif()
endif()
if (UNIX)
  add_test(NAME test_cmake_fetchcontent COMMAND /bin/sh
    ${PROJECT_SOURCE_DIR}/tests/test_cmake_fetchcontent.test
    "${CMAKE_COMMAND}")
endif()
if (BUILD_APPS)
  set(NOBUILD_TEST_NAMES ${NOBUILD_TEST_NAMES} test_json_parse_cli)
endif()

if (NOT DISABLE_JSON_POINTER)
    set(ALL_TEST_NAMES ${ALL_TEST_NAMES} test_json_pointer)
    set(ALL_TEST_NAMES ${ALL_TEST_NAMES} test_safe_json_pointer_set)
    # These also check json_pointer_set()
    set(ALL_TEST_NAMES ${ALL_TEST_NAMES} test_container_release)
    set(ALL_TEST_NAMES ${ALL_TEST_NAMES} test_self_alias)
    if (NOT DISABLE_JSON_PATCH)
        set(ALL_TEST_NAMES ${ALL_TEST_NAMES} test_json_patch)
    endif()
endif()

foreach(TESTNAME ${NOBUILD_TEST_NAMES})
add_test(NAME ${TESTNAME} COMMAND ${PROJECT_SOURCE_DIR}/tests/${TESTNAME}.test)
endforeach(TESTNAME)

foreach(TESTNAME ${ALL_TEST_NAMES})

add_executable(${TESTNAME} ${TESTNAME}.c)
add_test(NAME ${TESTNAME} COMMAND ${PROJECT_SOURCE_DIR}/tests/${TESTNAME}.test)

# XXX using the non-target_ versions of these doesn't work :(
target_include_directories(
  ${TESTNAME}
  PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}
  )
target_link_libraries(
  ${TESTNAME}
  PRIVATE
    ${PROJECT_NAME}
  )

endforeach(TESTNAME)

if (TARGET test_util_file_cloexec)
    target_link_libraries(test_util_file_cloexec PRIVATE Threads::Threads)
endif()
