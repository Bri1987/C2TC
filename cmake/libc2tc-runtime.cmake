set(libc2tc_runtime_source "${C2TC_RUNTIME_SRC}")
set(libc2tc_runtime_output "${CMAKE_BINARY_DIR}/libc2tc")
set(libc2tc_runtime_flags -O2 -fPIC
  "-I${libc2tc_runtime_source}"
  "-I${PROJECT_SOURCE_DIR}/libc2tc-macros/include"
  "-I${PROJECT_SOURCE_DIR}/rules_trustc")
foreach(directory IN ITEMS "" option result trustc_safety vec raw_vec map raw_table hash io)
  list(APPEND libc2tc_runtime_flags "-I${LIBTC}/src/${directory}")
endforeach()

file(GLOB libc2tc_runtime_sources CONFIGURE_DEPENDS "${libc2tc_runtime_source}/*.tc")
file(GLOB libc2tc_rule_sources CONFIGURE_DEPENDS
  "${PROJECT_SOURCE_DIR}/rules_trustc/*/tgt_refcount.tc"
  "${PROJECT_SOURCE_DIR}/rules_trustc/*/shim.tc")
list(APPEND libc2tc_runtime_sources ${libc2tc_rule_sources}
  "${LIBTC}/src/trustc_safety/trustc_safety.tc"
  "${LIBTC}/src/raw_table/raw_table.tc"
  "${LIBTC}/src/hash/sip.tc")

set(libc2tc_runtime_objects)
foreach(source IN LISTS libc2tc_runtime_sources)
  get_filename_component(directory "${source}" DIRECTORY)
  get_filename_component(module "${directory}" NAME)
  get_filename_component(name "${source}" NAME_WE)
  set(object "${libc2tc_runtime_output}/${module}-${name}.o")
  add_custom_command(OUTPUT "${object}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${libc2tc_runtime_output}"
    COMMAND "${TRUSTC_CLANG}" ${libc2tc_runtime_flags}
      -MD -MF "${object}.d" -MT "${object}" -c "${source}" -o "${object}"
    DEPENDS "${source}" "${TRUSTC_CLANG}"
    DEPFILE "${object}.d"
    VERBATIM)
  list(APPEND libc2tc_runtime_objects "${object}")
endforeach()

set(libc2tc_runtime_archive "${libc2tc_runtime_output}/libc2tc.a")
add_custom_command(OUTPUT "${libc2tc_runtime_archive}"
  COMMAND "${CMAKE_COMMAND}" -E rm -f "${libc2tc_runtime_archive}.tmp"
  COMMAND "${CMAKE_AR}" rcs "${libc2tc_runtime_archive}.tmp" ${libc2tc_runtime_objects}
  COMMAND "${CMAKE_COMMAND}" -E rename "${libc2tc_runtime_archive}.tmp" "${libc2tc_runtime_archive}"
  DEPENDS ${libc2tc_runtime_objects}
  VERBATIM)
add_custom_target(libc2tc DEPENDS "${libc2tc_runtime_archive}")

add_custom_target(check-libc2tc
  COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/run_smoke.py"
    --converter "$<TARGET_FILE:c2trustc>" --clang "${TRUSTC_CLANG}" --libtc "${LIBTC}"
    --runtime-src "${libc2tc_runtime_source}" --runtime-archive "${libc2tc_runtime_archive}"
    --rules "${CMAKE_BINARY_DIR}/rules_trustc" --suite pointer
    --out "${libc2tc_runtime_output}/check-pointer"
  DEPENDS c2trustc libc2tc
  USES_TERMINAL VERBATIM)

foreach(optimization IN ITEMS O0 O2)
  add_custom_target(check-libc2tc-pointer-roots-${optimization}
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/run_smoke.py"
      --converter "$<TARGET_FILE:c2trustc>" --clang "${TRUSTC_CLANG}" --libtc "${LIBTC}"
      --runtime-src "${libc2tc_runtime_source}" --runtime-archive "${libc2tc_runtime_archive}"
      --rules "${CMAKE_BINARY_DIR}/rules_trustc"
      --optimization=-${optimization}
      --source "${PROJECT_SOURCE_DIR}/tests/converter2_pointer_roots.c"
      --source "${PROJECT_SOURCE_DIR}/tests/volatile_fields.c"
      --source "${PROJECT_SOURCE_DIR}/tests/bit_field_reads.c"
      --source "${PROJECT_SOURCE_DIR}/tests/unused_parameters.c"
      --source "${PROJECT_SOURCE_DIR}/tests/converter_libyaml_patterns.c"
      --source "${PROJECT_SOURCE_DIR}/tests/grouped_null_initializers.c"
      --out "${libc2tc_runtime_output}/pointer-roots-${optimization}"
    DEPENDS c2trustc libc2tc
    USES_TERMINAL VERBATIM)
endforeach()
add_dependencies(check-libc2tc check-libc2tc-pointer-roots-O0 check-libc2tc-pointer-roots-O2)

add_custom_target(check-libc2tc-parity
  DEPENDS check-libc2tc check-converter2-source check-converter2-state)
