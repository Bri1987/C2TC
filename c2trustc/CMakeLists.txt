# TrustC generates these AST nodes, but its SDK does not export ENABLE_TC.
foreach(clang_include_dir IN LISTS CLANG_INCLUDE_DIRS)
  set(clang_type_nodes "${clang_include_dir}/clang/AST/TypeNodes.inc")
  if(EXISTS "${clang_type_nodes}")
    file(STRINGS "${clang_type_nodes}" clang_trustc_nodes
         REGEX "TYPE\\(InjectedTraitName," LIMIT_COUNT 1)
    if(clang_trustc_nodes)
      add_compile_definitions("$<$<COMPILE_LANGUAGE:CXX>:ENABLE_TC=1>")
    endif()
    break()
  endif()
endforeach()

set(PROTOCOL_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/protocols/emit.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/protocols/handle.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/protocols/plan.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/protocols/role.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/protocols/types.cpp")
add_library(c2trustc_core STATIC c2trustc_lib.cpp)
add_library(c2trustc_generators STATIC
    "${PROJECT_SOURCE_DIR}/libc2tc-macros/generator/record.cpp"
    "${PROJECT_SOURCE_DIR}/libc2tc-macros/generator/state_machine.cpp"
    "${PROJECT_SOURCE_DIR}/libc2tc-macros/generator/goto.cpp"
    "${PROJECT_SOURCE_DIR}/libc2tc-macros/generator/switch.cpp")
target_include_directories(c2trustc_generators PUBLIC
    "${PROJECT_SOURCE_DIR}/libc2tc-macros")
llvm_update_compile_flags(c2trustc_core)

target_include_directories(c2trustc_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(c2trustc_core SYSTEM PUBLIC ${CLANG_INCLUDE_DIRS} ${LLVM_INCLUDE_DIRS})
separate_arguments(llvm_definitions NATIVE_COMMAND "${LLVM_DEFINITIONS}")
target_compile_options(c2trustc_core PUBLIC ${llvm_definitions})
target_compile_definitions(c2trustc_core PUBLIC "-DCLANG_C_COMPILER=\"${CMAKE_C_COMPILER}\"")
target_compile_definitions(c2trustc_core PUBLIC "-DCLANG_CXX_COMPILER=\"${CMAKE_CXX_COMPILER}\"")
set(clang_resource_dir "${LLVM_LIBRARY_DIR}/clang/${LLVM_VERSION_MAJOR}")
set(clang_driver "${LLVM_TOOLS_BINARY_DIR}/clang${CMAKE_EXECUTABLE_SUFFIX}")
if(EXISTS "${clang_driver}")
  execute_process(
    COMMAND "${clang_driver}" -print-resource-dir
    OUTPUT_VARIABLE clang_resource_dir
    OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY
  )
endif()
target_compile_definitions(c2trustc_core PUBLIC "-DCLANG_RESOURCE_DIR=\"${clang_resource_dir}\"")
target_compile_definitions(c2trustc_core PUBLIC "-DCOMPAT_INCLUDE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/compat\"")
target_compile_definitions(c2trustc_core PUBLIC "-DRULES_IR_DIR=\"${CMAKE_BINARY_DIR}/rules_trustc\"")

if (APPLE)
  execute_process(
    COMMAND xcrun --show-sdk-path
    OUTPUT_VARIABLE MACOS_SDK_PATH
    OUTPUT_STRIP_TRAILING_WHITESPACE
  )
  target_compile_definitions(c2trustc_core PUBLIC "-DMACOS_SDK_PATH=\"${MACOS_SDK_PATH}\"")
endif()

llvm_map_components_to_libnames(llvm_libs support)

add_library(c2trustc_frontend STATIC frontend_action.cpp logging.cpp)
llvm_update_compile_flags(c2trustc_frontend)
target_include_directories(c2trustc_frontend SYSTEM PRIVATE ${CLANG_INCLUDE_DIRS} ${LLVM_INCLUDE_DIRS})
target_compile_options(c2trustc_frontend PRIVATE ${llvm_definitions})
target_link_libraries(c2trustc_frontend PUBLIC clang-cpp ${llvm_libs})

add_library(c2trustc_protocols STATIC ${PROTOCOL_SOURCES})
llvm_update_compile_flags(c2trustc_protocols)
target_include_directories(c2trustc_protocols PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(c2trustc_protocols SYSTEM PUBLIC ${CLANG_INCLUDE_DIRS} ${LLVM_INCLUDE_DIRS})
target_compile_options(c2trustc_protocols PRIVATE ${llvm_definitions})
target_compile_definitions(c2trustc_protocols PRIVATE "RULES_SRC_DIR=\"${PROJECT_SOURCE_DIR}/rules_trustc\"")
target_link_libraries(c2trustc_protocols PUBLIC clang-cpp ${llvm_libs})

add_clang_executable(c2trustc PARTIAL_SOURCES_INTENDED c2trustc.cpp)
target_link_libraries(c2trustc PRIVATE c2trustc_core)

add_clang_executable(cpp-rule-indexer PARTIAL_SOURCES_INTENDED
    rule_preprocessing/cpp_rule_indexer.cpp)
target_link_libraries(cpp-rule-indexer PRIVATE c2trustc_core)

add_subdirectory(converter2 EXCLUDE_FROM_ALL)
target_link_libraries(c2trustc_core PUBLIC c2trustc_converter2)
