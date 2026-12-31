set(target ${CMAKE_PROJECT_NAME}_base)

add_library(${target}
  SHARED

  api.h

  action/base.cpp
  action/base.h
  action/parameter.cpp
  action/parameter.h
  action/registry.cpp
  action/registry.h

  command/base.cpp
  command/base.h
  command/stack.cpp
  command/stack.h

  context/context.cpp
  context/context.h
  context/manager.h
  context/manager.cpp
  context/notice.cpp
  context/notice.h
  context/state.cpp
  context/state.h
  context/stateregistry.h

  notice/base.cpp
  notice/base.h

  panel/base.cpp
  panel/registry.cpp
  panel/base.h
  panel/registry.h
  panel/type.h

  system/registry.cpp
  system/registry.h
  system/system.cpp
  system/system.h

  tool/base.cpp
  tool/base.h
  tool/registry.cpp
  tool/registry.h
)

target_include_directories(${target}
    PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(${target}
  PUBLIC
    tf
    plug
    vt
)

ed_check_exports(${target})

foreach (test
  testActionRegistry
  testCommandStack
  testContext
  testContextManager
  testContextNotice
  testParameter
  testPanelRegistry
  testSystemRegistry
  testSystemRegistryEmpty
)
  ed_add_test(${test} ${target})
endforeach ()

# usdeed_base does not export the TfSingleton of its singletons: the test
# compiles their sources again.
ed_add_test(testSingletons ${target})
target_sources(testSingletons
  PRIVATE
    action/registry.cpp
    context/manager.cpp
    panel/registry.cpp
    system/registry.cpp
)

# libFuzzer is part of Clang only. In the asan preset, -fsanitize=fuzzer-no-link
# guides the fuzzer. The clang build only runs the saved inputs. Only the fuzzer
# gets -fsanitize=fuzzer, which adds a main.
if (CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
  add_executable(fuzzCommandStack testenv/fuzzCommandStack.cpp)
  target_compile_options(fuzzCommandStack PRIVATE -fsanitize=fuzzer)
  target_link_options(fuzzCommandStack PRIVATE -fsanitize=fuzzer)
  target_link_libraries(fuzzCommandStack PRIVATE ${target})
  # -runs=0: run the saved inputs, and no new ones.
  add_test(NAME fuzzCommandStack
    COMMAND fuzzCommandStack -runs=0
      ${CMAKE_CURRENT_SOURCE_DIR}/testenv/fuzzCommandStack.inputs)
  set_tests_properties(fuzzCommandStack PROPERTIES
    TIMEOUT 60
    ENVIRONMENT "LSAN_OPTIONS=suppressions='${CMAKE_SOURCE_DIR}/tools/lsan.supp'")
endif ()
