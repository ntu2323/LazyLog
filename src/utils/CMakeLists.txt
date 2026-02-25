set(UTILS_SRC
    ${CMAKE_CURRENT_SOURCE_DIR}/properties.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/sequencer.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/timer.cc)
set(UTILS_SRC ${UTILS_SRC} PARENT_SCOPE)

# Only dursvr exists when this runs; other targets add UTILS_SRC in their own CMakeLists
target_sources(dursvr PRIVATE ${UTILS_SRC})
