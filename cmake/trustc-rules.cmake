file(GLOB rule_modules CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/rules_trustc/*")
# 目标规则增删时重配构建，及时删除旧输出，避免继续加载已移除的模型规则。
file(GLOB rule_target_sources CONFIGURE_DEPENDS
  "${PROJECT_SOURCE_DIR}/rules_trustc/*/bindings_*.tc")
file(GLOB common_headers CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/rules_trustc/common/*.h")
file(GLOB_RECURSE platform_headers CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/c2trustc/compat/*.h")
list(APPEND platform_headers "${PROJECT_SOURCE_DIR}/rules_trustc/ip/ip_abi.h")
set(common_options)
foreach(header IN LISTS common_headers)
  list(APPEND common_options "--common-header=${header}")
endforeach()
set(rule_parts)
set(rule_target_outputs)
set(rule_generator "${PROJECT_SOURCE_DIR}/rules_trustc/tools/generate_ir.py")
set(rule_ast_flags -Wno-nullability-completeness
  "-I${PROJECT_SOURCE_DIR}/rules_trustc" "-I${PROJECT_SOURCE_DIR}/libc2tc/src"
  "-I${PROJECT_SOURCE_DIR}/libc2tc-macros/include")
foreach(directory IN ITEMS "" option trustc_safety vec raw_vec io)
  list(APPEND rule_ast_flags "-I${LIBTC}/src/${directory}")
endforeach()
if(APPLE)
  execute_process(COMMAND xcrun --show-sdk-path OUTPUT_VARIABLE rule_sdk OUTPUT_STRIP_TRAILING_WHITESPACE)
  # TrustC 方法名不应被 SDK 的同名 Fortify 宏替换；这里只解析规则声明。
  list(APPEND rule_ast_flags -isysroot "${rule_sdk}" -D_FORTIFY_SOURCE=0)
endif()
set(TRUSTC_RULE_FLAGS "" CACHE STRING "Additional target flags for TrustC rule extraction")
separate_arguments(rule_extra_flags NATIVE_COMMAND "${TRUSTC_RULE_FLAGS}")
list(APPEND rule_ast_flags ${rule_extra_flags})
# Use the same platform selection and include paths as target rule extraction.
set(symbol_includes "#include \"libc2tc.th\"\n#include \"libc2tc_macros.th\"\n#include \"cast.th\"\n")
foreach(module_dir IN LISTS rule_modules)
  if(NOT EXISTS "${module_dir}/src.c")
    continue()
  endif()
  get_filename_component(module "${module_dir}" NAME)
  if(module MATCHES "^(eventfd|getrandom)$" AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    continue()
  endif()
  if(EXISTS "${module_dir}/${module}.th")
    string(APPEND symbol_includes "#include \"${module}/${module}.th\"\n")
  endif()
  set(part "${CMAKE_BINARY_DIR}/rules_index/parts/${module}.json")
  add_custom_command(OUTPUT "${part}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/rules_index/parts"
    COMMAND $<TARGET_FILE:cpp-rule-indexer> --dir "${module_dir}" -o "${part}"
    DEPENDS cpp-rule-indexer "${module_dir}/src.c" ${common_headers} ${platform_headers}
    VERBATIM)
  list(APPEND rule_parts "${part}")
  foreach(model IN ITEMS unsafe refcount)
    set(output "${CMAKE_BINARY_DIR}/rules_trustc/${module}/ir_${model}.json")
    set(binding "${module_dir}/bindings_${model}.tc")
    if(EXISTS "${binding}")
      add_custom_command(OUTPUT "${output}"
        COMMAND "${Python3_EXECUTABLE}" "${rule_generator}"
          --clang "${TRUSTC_CLANG}" --source "${binding}"
          --output "${output}" --depfile "${output}.d" -- ${rule_ast_flags}
        DEPENDS "${binding}" "${rule_generator}" "${TRUSTC_CLANG}"
        DEPFILE "${output}.d"
        VERBATIM)
      list(APPEND rule_target_outputs "${output}")
    endif()
  endforeach()
endforeach()
# Preprocess declarations directly. The rule indexer itself links converter2.
set(symbol_source "${CMAKE_CURRENT_BINARY_DIR}/runtime_symbols.tc")
set(symbol_table "${CMAKE_CURRENT_BINARY_DIR}/runtime_symbols.inc")
set(symbol_generator "${PROJECT_SOURCE_DIR}/c2trustc/converter2/runtime_symbols.py")
file(GENERATE OUTPUT "${symbol_source}" CONTENT "${symbol_includes}")
add_custom_command(OUTPUT "${symbol_table}"
  COMMAND "${Python3_EXECUTABLE}" "${symbol_generator}"
          "${TRUSTC_CLANG}" "${symbol_source}" "${symbol_table}"
          "${C2TC_RUNTIME_SRC}" "${PROJECT_SOURCE_DIR}/libc2tc-macros"
          "${PROJECT_SOURCE_DIR}/rules_trustc" "${LIBTC}/src"
          "-I${C2TC_RUNTIME_SRC}" ${rule_ast_flags}
  DEPENDS "${symbol_generator}" "${symbol_source}" "${TRUSTC_CLANG}"
  DEPFILE "${symbol_table}.d"
  VERBATIM)
add_custom_target(runtime-symbols DEPENDS "${symbol_table}")
add_dependencies(c2trustc_converter2 runtime-symbols)
target_include_directories(c2trustc_converter2 PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")

set(rule_indexes "${CMAKE_BINARY_DIR}/rules_index/c.json" "${CMAKE_BINARY_DIR}/rules_index/cpp.json")
file(GLOB generated_parts "${CMAKE_BINARY_DIR}/rules_index/parts/*.json")
foreach(part IN LISTS generated_parts)
  if(NOT part IN_LIST rule_parts)
    file(REMOVE "${part}" ${rule_indexes})
  endif()
endforeach()
file(GLOB generated_targets "${CMAKE_BINARY_DIR}/rules_trustc/*/ir_*.json")
foreach(output IN LISTS generated_targets)
  if(NOT output IN_LIST rule_target_outputs)
    file(REMOVE "${output}" "${output}.d")
  endif()
endforeach()
add_custom_command(OUTPUT ${rule_indexes}
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/rules_index"
  COMMAND $<TARGET_FILE:cpp-rule-indexer> ${common_options} -o "${CMAKE_BINARY_DIR}/rules_index" ${rule_parts}
  DEPENDS cpp-rule-indexer ${rule_parts} ${common_headers} VERBATIM)
add_custom_target(preprocess-trustc-rules ALL DEPENDS ${rule_indexes} ${rule_target_outputs})

set(cpp_rule_tests "${PROJECT_SOURCE_DIR}/rules_trustc/tests/cpp")
add_custom_target(check-rules-atomic-keys
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/atomic-keys"
  COMMAND $<TARGET_FILE:cpp-rule-indexer> --dir "${cpp_rule_tests}/stdatomic"
          -o "${CMAKE_BINARY_DIR}/atomic-keys/stdatomic.json"
  COMMAND "${Python3_EXECUTABLE}" -c
          "import json,sys; d=json.load(open(sys.argv[1])); assert not d['c']; r=d['cpp']['atomic_flag_clear']; assert len(r)==1 and r[0]['dir']=='stdatomic' and r[0]['name']=='f1' and r[0]['since']==11 and r[0]['until']==23; print('upstream stdatomic C++ index: PASS')"
          "${CMAKE_BINARY_DIR}/atomic-keys/stdatomic.json"
  DEPENDS cpp-rule-indexer USES_TERMINAL VERBATIM)

# 验证显式转换和 C++ 临时包装生成相同的规则键。
add_custom_target(check-rules-cast-keys
  COMMAND $<TARGET_FILE:cpp-rule-indexer> --dir "${cpp_rule_tests}/fs_path"
          -o "${CMAKE_BINARY_DIR}/atomic-keys/fs_path.json"
  COMMAND "${Python3_EXECUTABLE}" -c
          "import json,sys; d=json.load(open(sys.argv[1])); assert not d['c'] and sorted((r['name'],r['since'],r['dir']) for rs in d['cpp'].values() for r in rs)==[(n,17,'fs_path') for n in ['f1','f2','t1','t2']]; print('fs_path cast and implicit-wrapper index: PASS')"
          "${CMAKE_BINARY_DIR}/atomic-keys/fs_path.json"
  DEPENDS check-rules-atomic-keys USES_TERMINAL VERBATIM)

set(rule_audit)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  list(APPEND rule_audit
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/rules_trustc/tools/audit_c_targets.py"
          --index-dir "${CMAKE_BINARY_DIR}/rules_index/parts" --cc "${TRUSTC_CLANG}"
          --rules-dir "${CMAKE_BINARY_DIR}/rules_trustc")
endif()
add_custom_target(check-rules
  ${rule_audit}
  COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/rules_trustc/tools/check_rules.py"
          --rules-dir "${CMAKE_BINARY_DIR}/rules_trustc"
  COMMAND "${GNU_MAKE}" -C "${PROJECT_SOURCE_DIR}/rules_trustc/tests" check
          "RULES_IR_DIR=${CMAKE_BINARY_DIR}/rules_trustc" "PYTHON=${Python3_EXECUTABLE}"
          "TRUSTC_CLANG=${TRUSTC_CLANG}" "LIBTC=${LIBTC}"
  DEPENDS preprocess-trustc-rules USES_TERMINAL VERBATIM)

function(add_rule_check group)
  set(extra_commands)
  if(group STREQUAL "cstdlib")
    list(APPEND extra_commands
      COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/rules_trustc/tests/check_generation.py"
              --clang "${TRUSTC_CLANG}" -- ${rule_ast_flags})
  endif()
  add_custom_target(check-rules-${group}
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/rules_trustc/tools/check_rules.py"
            --rules-dir "${CMAKE_BINARY_DIR}/rules_trustc"
    ${extra_commands}
    COMMAND "${GNU_MAKE}" -C "${PROJECT_SOURCE_DIR}/rules_trustc/tests" check-${group}
            "RULES_IR_DIR=${CMAKE_BINARY_DIR}/rules_trustc" "PYTHON=${Python3_EXECUTABLE}"
            "TRUSTC_CLANG=${TRUSTC_CLANG}" "LIBTC=${LIBTC}"
    DEPENDS preprocess-trustc-rules USES_TERMINAL VERBATIM)
endfunction()

foreach(group IN ITEMS types errno builtin signal cstdlib cstring stdio fd wait
    time-core strftime records dirent system attributes addresses queries socket)
  add_rule_check("${group}")
endforeach()
