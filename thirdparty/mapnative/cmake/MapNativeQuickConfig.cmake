include(CMakeFindDependencyMacro)
find_dependency(Qt6 6.11.1 EXACT COMPONENTS Quick OpenGL Network)
if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR
   NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR
   NOT CMAKE_CXX_COMPILER_VERSION VERSION_EQUAL "13.1.0")
    message(FATAL_ERROR "Use the Windows Qt 6.11.1 GNU 13.1.0 kit matching MapNativeQuick (8-byte pointers).")
endif()
include("${CMAKE_CURRENT_LIST_DIR}/MapNativeQuickTargets.cmake")
set(MapNativeQuick_RUNTIME_FILES "$<TARGET_FILE:MapNative::qmapnative>")
if(ON)
    list(APPEND MapNativeQuick_RUNTIME_FILES "${CMAKE_CURRENT_LIST_DIR}/../bin/shaderc_shared.dll")
endif()
