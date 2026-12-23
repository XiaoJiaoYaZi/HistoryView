#----------------------------------------------------------------
# Generated CMake target import file for configuration "Release".
#----------------------------------------------------------------

# Commands may need to know the format version.
set(CMAKE_IMPORT_FILE_VERSION 1)

# Import target "MapNative::qmapnative" for configuration "Release"
set_property(TARGET MapNative::qmapnative APPEND PROPERTY IMPORTED_CONFIGURATIONS RELEASE)
set_target_properties(MapNative::qmapnative PROPERTIES
  IMPORTED_IMPLIB_RELEASE "${_IMPORT_PREFIX}/lib/libqmapnative.dll.a"
  IMPORTED_LINK_DEPENDENT_LIBRARIES_RELEASE "Qt6::Core;Qt6::Gui"
  IMPORTED_LOCATION_RELEASE "${_IMPORT_PREFIX}/bin/libqmapnative.dll"
  )

list(APPEND _cmake_import_check_targets MapNative::qmapnative )
list(APPEND _cmake_import_check_files_for_MapNative::qmapnative "${_IMPORT_PREFIX}/lib/libqmapnative.dll.a" "${_IMPORT_PREFIX}/bin/libqmapnative.dll" )

# Import target "MapNative::mapnative-quick" for configuration "Release"
set_property(TARGET MapNative::mapnative-quick APPEND PROPERTY IMPORTED_CONFIGURATIONS RELEASE)
set_target_properties(MapNative::mapnative-quick PROPERTIES
  IMPORTED_LINK_INTERFACE_LANGUAGES_RELEASE "CXX"
  IMPORTED_LOCATION_RELEASE "${_IMPORT_PREFIX}/lib/libmapnative-quick.a"
  )

list(APPEND _cmake_import_check_targets MapNative::mapnative-quick )
list(APPEND _cmake_import_check_files_for_MapNative::mapnative-quick "${_IMPORT_PREFIX}/lib/libmapnative-quick.a" )

# Commands beyond this point should not need to know the version.
set(CMAKE_IMPORT_FILE_VERSION)
