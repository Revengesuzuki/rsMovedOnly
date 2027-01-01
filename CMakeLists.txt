cmake_minimum_required(VERSION 3.20)
project(rsMovedOnly VERSION 3.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Threads REQUIRED)

add_library(rsmo STATIC
  src/align.cpp
  src/build.cpp
  src/compare.cpp
  src/git.cpp
  src/lexer.cpp
  src/machine.cpp
  src/object.cpp
  src/objects.cpp
  src/objects_command.cpp
  src/pieces.cpp
  src/process.cpp
  src/reach.cpp
  src/snapshot.cpp
  src/split.cpp
  src/split_command.cpp
  src/stdheaders.cpp
  src/stop.cpp
  src/surroundings.cpp)
target_include_directories(rsmo PUBLIC src)
target_link_libraries(rsmo PUBLIC Threads::Threads)
if(MSVC)
  target_compile_options(rsmo PUBLIC /W4 /permissive- /utf-8)
else()
  target_compile_options(rsmo PUBLIC -Wall -Wextra -Wshadow)
endif()

add_executable(rsmovedonly src/main.cpp)
target_link_libraries(rsmovedonly PRIVATE rsmo)
target_compile_definitions(rsmovedonly PRIVATE RSMOVEDONLY_VERSION="${PROJECT_VERSION}")
install(TARGETS rsmovedonly)

include(CTest)
if(BUILD_TESTING)
  add_executable(rsmo_tests tests/main.cpp tests/build.cpp tests/cases.cpp tests/objects.cpp tests/reading.cpp tests/split.cpp tests/spoil.cpp)
  target_link_libraries(rsmo_tests PRIVATE rsmo)
  add_test(NAME rsmo_tests COMMAND rsmo_tests)
  add_executable(fake_git tests/fake_git.cpp)
  add_test(NAME command_line COMMAND ${CMAKE_COMMAND} -DTOOL=$<TARGET_FILE:rsmovedonly> -DFAKE_GIT=$<TARGET_FILE:fake_git>
    -DWORK=${CMAKE_CURRENT_BINARY_DIR}/command_line -DVERSION=${PROJECT_VERSION}
    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/command_line.cmake)
  add_test(NAME split COMMAND ${CMAKE_COMMAND} -DTOOL=$<TARGET_FILE:rsmovedonly> -DWORK=${CMAKE_CURRENT_BINARY_DIR}/split_test
    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/split.cmake)
  # Its own compiler has to make object files that the tool can read.
  if(CMAKE_SIZEOF_VOID_P EQUAL 8 AND (CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$" OR (CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$" AND NOT WIN32)))
    add_test(NAME objects COMMAND ${CMAKE_COMMAND} -DTOOL=$<TARGET_FILE:rsmovedonly> -DCOMPILER=${CMAKE_CXX_COMPILER} -DMSVC=${MSVC}
      -DWORK=${CMAKE_CURRENT_BINARY_DIR}/objects_test -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/objects.cmake)
  endif()
  if(UNIX)
    add_test(NAME split_stopped COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/stop.sh $<TARGET_FILE:rsmovedonly> ${CMAKE_CURRENT_BINARY_DIR}/stop_test)
    add_test(NAME before_the_commit COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/now.sh $<TARGET_FILE:rsmovedonly> ${CMAKE_CURRENT_BINARY_DIR}/now_test)
  endif()
  # The same with settings of git that change what it prints
  add_test(NAME command_line_settings COMMAND ${CMAKE_COMMAND} -DTOOL=$<TARGET_FILE:rsmovedonly> -DFAKE_GIT=$<TARGET_FILE:fake_git>
    -DWORK=${CMAKE_CURRENT_BINARY_DIR}/command_line_settings -DVERSION=${PROJECT_VERSION} -DSETTINGS=ON
    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/command_line.cmake)
endif()
