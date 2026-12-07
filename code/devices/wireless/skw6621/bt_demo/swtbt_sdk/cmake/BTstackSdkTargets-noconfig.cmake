#----------------------------------------------------------------
# Generated CMake target import file.
#----------------------------------------------------------------

# Commands may need to know the format version.
set(CMAKE_IMPORT_FILE_VERSION 1)

# Import target "BTstack::SDK" for configuration ""
set_property(TARGET BTstack::SDK APPEND PROPERTY IMPORTED_CONFIGURATIONS NOCONFIG)
set_target_properties(BTstack::SDK PROPERTIES
  IMPORTED_LINK_INTERFACE_LANGUAGES_NOCONFIG "C"
  IMPORTED_LOCATION_NOCONFIG "${_IMPORT_PREFIX}/lib/libbtstack_swt.a"
  )

list(APPEND _IMPORT_CHECK_TARGETS BTstack::SDK )
list(APPEND _IMPORT_CHECK_FILES_FOR_BTstack::SDK "${_IMPORT_PREFIX}/lib/libbtstack_swt.a" )

# Commands beyond this point should not need to know the version.
set(CMAKE_IMPORT_FILE_VERSION)
