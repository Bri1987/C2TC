# Source-based conversion and the reusable rule and analysis facilities.
# Module boundaries and migration order are defined in DESIGN.md.
add_library(c2trustc_converter2 STATIC
    analysis.cpp
    ast_helpers.cpp
    combine.cpp
    converter.cpp
    emit/emitter.cpp
    emit/emit_support.cpp
    emit/types.cpp
    emit/records.cpp
    emit/expressions.cpp
    models/boxed_vars.cpp
    plan.cpp
    printer.cpp
    source.cpp
    support.cpp
    trustc_files.cpp
    translation_rule.cpp
    rules/decls.cpp
    rules/expr_matcher.cpp
    rules/registry.cpp
    rules/rule_keys.cpp
    rules/rules_loader.cpp
    rules/type_matcher.cpp)

llvm_update_compile_flags(c2trustc_converter2)
target_include_directories(c2trustc_converter2 PUBLIC
    "${PROJECT_SOURCE_DIR}/c2trustc")
target_include_directories(c2trustc_converter2 SYSTEM PUBLIC
    ${CLANG_INCLUDE_DIRS} ${LLVM_INCLUDE_DIRS})
separate_arguments(llvm_definitions NATIVE_COMMAND "${LLVM_DEFINITIONS}")
target_compile_options(c2trustc_converter2 PUBLIC ${llvm_definitions})
target_compile_definitions(c2trustc_converter2 PRIVATE
    "RULES_INDEX_DIR=\"${CMAKE_BINARY_DIR}/rules_index\""
    "RULES_IR_DIR=\"${CMAKE_BINARY_DIR}/rules_trustc\"")
llvm_map_components_to_libnames(llvm_libs support)
target_link_libraries(c2trustc_converter2 PUBLIC clang-cpp ${llvm_libs})
target_link_libraries(c2trustc_converter2 PRIVATE
    c2trustc_frontend c2trustc_generators c2trustc_protocols)

foreach(check IN ITEMS state source)
    add_executable(converter2-${check} EXCLUDE_FROM_ALL "${PROJECT_SOURCE_DIR}/tests/converter2_${check}.cpp")
    llvm_update_compile_flags(converter2-${check})
    target_link_libraries(converter2-${check} PRIVATE c2trustc_converter2)
    add_custom_target(check-converter2-${check}
        COMMAND "$<TARGET_FILE:converter2-${check}>"
        DEPENDS converter2-${check} USES_TERMINAL VERBATIM)
endforeach()
