set(project ${CMAKE_PROJECT_NAME})

add_executable(${CMAKE_PROJECT_NAME}
    main.cpp
)

target_link_libraries(${CMAKE_PROJECT_NAME}
     PRIVATE
     ${CMAKE_PROJECT_NAME}_base
)

target_compile_definitions(${CMAKE_PROJECT_NAME}
     PRIVATE
     ED_CORE_PLUGINFO="$<TARGET_FILE_DIR:usdeedCore>/plugInfo.json"
)

add_dependencies(${CMAKE_PROJECT_NAME} usdeedCore)

# sway and Wayland: not on Windows or macOS.
if (UNIX AND NOT APPLE)
  # The app in a private sway (tools/offscreen.sh). noDisplay and noEGL: the two
  # failures at the start. iniHome and iniNone: the folders of imgui.ini. signal,
  # signalTwice, and signalHidden: SIGINT and SIGTERM.
  foreach (mode start noDisplay noEGL iniHome iniNone signal signalTwice
      signalHidden)
    add_test(NAME testApp.${mode}
      COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/testenv/testApp.sh ${mode}
        $<TARGET_FILE:${CMAKE_PROJECT_NAME}>)
  endforeach ()
  set(app_tests testApp.start testApp.noDisplay testApp.noEGL testApp.iniHome
    testApp.iniNone testApp.signal testApp.signalTwice testApp.signalHidden)
  # The tests that wait for the app to draw.
  set(start_tests testApp.start testApp.iniHome testApp.iniNone testApp.signal
    testApp.signalTwice testApp.signalHidden)
  # The UI tests (usdeed/core/testenv/uiTests.cpp), in one start of the app.
  if (ED_UI_TESTS)
    add_test(NAME testApp.ui
      COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/testenv/testApp.sh ui
        $<TARGET_FILE:${CMAKE_PROJECT_NAME}>)
    list(APPEND app_tests testApp.ui)
    list(APPEND start_tests testApp.ui)
  endif ()
  add_test(NAME testApp.start.valgrind CONFIGURATIONS valgrind
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/testenv/testApp.sh start
      ${ED_VALGRIND}
      # The app has hundreds of "possibly lost" blocks of libraries: no record of
    # them, only their count in the summary of valgrind.
      --show-leak-kinds=definite
      # glfwTerminate unloads the drivers: keep their names for the suppressions.
      --keep-debuginfo=yes --num-callers=30
      $<TARGET_FILE:${CMAKE_PROJECT_NAME}>)
  set_tests_properties(${app_tests} testApp.start.valgrind PROPERTIES
    TIMEOUT 60
    ENVIRONMENT "LSAN_OPTIONS=suppressions='${CMAKE_SOURCE_DIR}/tools/lsan.supp'")
  # OFFSCREEN_TIMEOUT: with ASan and under the load of tools/check.sh, a start
  # comes close to the 30 s of the script, or takes more.
  set_tests_properties(${start_tests} PROPERTIES TIMEOUT 180)
  set_property(TEST ${start_tests} APPEND PROPERTY
    ENVIRONMENT "OFFSCREEN_TIMEOUT=150")
  # Only the `asan` build reads ASAN_OPTIONS.
  # exitcode: an error of ASan or UBSan must not exit with 1, the status that
  # noDisplay and noEGL expect.
  # fast_unwind_on_malloc: the default stacks stop in the drivers that
  # glfwTerminate unloads, before a name that tools/lsan.supp can use.
  set_property(TEST ${app_tests} APPEND PROPERTY
    ENVIRONMENT "ASAN_OPTIONS=exitcode=99:fast_unwind_on_malloc=0")
  set_tests_properties(testApp.start.valgrind PROPERTIES
    LABELS valgrind
    TIMEOUT 300
    # Not the GPU: valgrind does not know the memory that its driver shares with
    # the kernel, and tools/valgrind.supp is for the software driver.
    ENVIRONMENT "OFFSCREEN_TIMEOUT=280;OFFSCREEN_SOFTWARE=1")
endif ()
