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

# Loaded at run time, so not linked: build it with the executable.
add_dependencies(${CMAKE_PROJECT_NAME} usdeedCore)
