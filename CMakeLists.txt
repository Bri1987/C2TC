cmake_minimum_required(VERSION 3.20)
project(c2trustc LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug)
endif()
if(MSVC)
  message(FATAL_ERROR "[C2TC-UNSUPPORTED] MSVC is not supported")
endif()
add_compile_options(-Wall -Werror)

foreach(language IN ITEMS C CXX)
  if(NOT CMAKE_${language}_COMPILER_ID STREQUAL "Clang" OR
     NOT CMAKE_${language}_COMPILER_VERSION MATCHES "^15([.]|$)")
    message(FATAL_ERROR "C2TC requires Clang 15 for ${language}. Set CMAKE_${language}_COMPILER to the TrustC Clang 15 compiler.")
  endif()
endforeach()

find_package(LLVM 15 REQUIRED CONFIG)
find_package(Clang REQUIRED CONFIG HINTS "${LLVM_CMAKE_DIR}/../clang")
# The TrustC 15 build exports ClangConfig.cmake without a version file.
foreach(clang_include_dir IN LISTS CLANG_INCLUDE_DIRS)
  set(clang_version_header "${clang_include_dir}/clang/Basic/Version.inc")
  if(EXISTS "${clang_version_header}")
    file(STRINGS "${clang_version_header}" clang_version_major
         REGEX "^#define[ \t]+CLANG_VERSION_MAJOR[ \t]+[0-9]+" LIMIT_COUNT 1)
    break()
  endif()
endforeach()
if(NOT clang_version_major MATCHES "^#define[ \t]+CLANG_VERSION_MAJOR[ \t]+15$")
  message(FATAL_ERROR "C2TC requires the Clang 15 development files. Set Clang_DIR to the TrustC Clang 15 CMake package.")
endif()
find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)
list(APPEND CMAKE_MODULE_PATH "${LLVM_CMAKE_DIR}" "${CLANG_CMAKE_DIR}")
include(AddLLVM)
include(AddClang)
message(STATUS "Using LLVM ${LLVM_PACKAGE_VERSION} in ${LLVM_DIR}")

add_subdirectory(c2trustc)
set_target_properties(c2trustc PROPERTIES EXCLUDE_FROM_ALL TRUE)

set(TRUSTC_CLANG "${PROJECT_SOURCE_DIR}/../llvm-project/build/bin/clang" CACHE FILEPATH "TrustC compiler")
set(LIBTC "${PROJECT_SOURCE_DIR}/../llvm-project/libtc" CACHE PATH "TrustC standard library")
set(C2TC_RUNTIME_SRC "${PROJECT_SOURCE_DIR}/libc2tc/src" CACHE PATH "v1 runtime source directory")
find_program(GNU_MAKE NAMES gmake make)
if(NOT GNU_MAKE)
  set(GNU_MAKE make)
endif()
add_custom_target(check-library
  COMMAND "${GNU_MAKE}" -C "${PROJECT_SOURCE_DIR}/libc2tc" check
          "TRUSTC_CLANG=${TRUSTC_CLANG}" "LIBTC=${LIBTC}" "PYTHON=${Python3_EXECUTABLE}"
  USES_TERMINAL VERBATIM)

# 宏模块复用运行库的定向检查，不重跑整库 gate。
add_custom_target(check-macros
  COMMAND "${GNU_MAKE}" -C "${PROJECT_SOURCE_DIR}/libc2tc-macros" check
          "TRUSTC_CLANG=${TRUSTC_CLANG}" "LIBTC=${LIBTC}" "PYTHON=${Python3_EXECUTABLE}"
  USES_TERMINAL VERBATIM)

include(cmake/trustc-rules.cmake)

# CLI 显式构建时先生成当前 TrustC 规则。
add_dependencies(c2trustc preprocess-trustc-rules)

# 验证 C 和 C++ 调用方能通过同一组 compat 声明链接 C 实现。
add_custom_target(check-compat-linkage
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/compat-linkage"
  COMMAND "${CMAKE_C_COMPILER}" -std=gnu11 -O0 -c
          "${PROJECT_SOURCE_DIR}/tests/compat_helpers.c"
          -o "${CMAKE_BINARY_DIR}/compat-linkage/helpers.o"
  COMMAND "${CMAKE_C_COMPILER}" -std=gnu11 -O0 -I "${PROJECT_SOURCE_DIR}/c2trustc/compat"
          "${PROJECT_SOURCE_DIR}/tests/compat_linkage.c"
          "${CMAKE_BINARY_DIR}/compat-linkage/helpers.o"
          -o "${CMAKE_BINARY_DIR}/compat-linkage/client-c"
  COMMAND "${CMAKE_BINARY_DIR}/compat-linkage/client-c"
  COMMAND "${CMAKE_CXX_COMPILER}" -std=c++17 -O0 -I "${PROJECT_SOURCE_DIR}/c2trustc/compat"
          -x c++ -c "${PROJECT_SOURCE_DIR}/tests/compat_linkage.c"
          -o "${CMAKE_BINARY_DIR}/compat-linkage/client-cpp.o"
  COMMAND "${CMAKE_CXX_COMPILER}" "${CMAKE_BINARY_DIR}/compat-linkage/client-cpp.o"
          "${CMAKE_BINARY_DIR}/compat-linkage/helpers.o"
          -o "${CMAKE_BINARY_DIR}/compat-linkage/client-cpp"
  COMMAND "${CMAKE_BINARY_DIR}/compat-linkage/client-cpp"
  COMMAND "${CMAKE_COMMAND}" -E echo "compat C/C++ callers linked to C helpers: PASS"
  USES_TERMINAL VERBATIM)

include(cmake/libc2tc-runtime.cmake)

function(add_converter_check name suite)
  add_custom_target(check-converter-${name}
    COMMAND "${Python3_EXECUTABLE}"
            "${PROJECT_SOURCE_DIR}/tests/run_smoke.py"
            --converter "$<TARGET_FILE:c2trustc>"
            --clang "${TRUSTC_CLANG}" --libtc "${LIBTC}"
            --runtime-src "${libc2tc_runtime_source}" --runtime-archive "${libc2tc_runtime_archive}"
            --rules "${CMAKE_BINARY_DIR}/rules_trustc" --suite ${suite}
            --out "${CMAKE_BINARY_DIR}/converter-${name}"
    DEPENDS c2trustc libc2tc VERBATIM)
  add_dependencies(check-libc2tc-parity check-converter-${name})
endfunction()

foreach(suite IN ITEMS pointer pointerviews literal cast variadic format recordbytes compound flexible assertdecl)
  add_converter_check("${suite}" "${suite}")
endforeach()
add_converter_check(smoke entry)
add_custom_target(check-converter2-pointerviews DEPENDS check-converter-pointerviews)

# 固定上游已有 C 测试原文复用，核对实际转译行为。
foreach(suite IN ITEMS strings union multi goto)
  add_converter_check("upstream-${suite}" "upstream-${suite}")
endforeach()

add_converter_check(security security)
add_converter_check(signal-alias signalalias)
add_converter_check(typedefs typedefs)

add_custom_target(check-converter DEPENDS check-libc2tc-parity)
