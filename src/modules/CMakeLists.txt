SUBDIRLIST(SUBDIRS ${CMAKE_CURRENT_SOURCE_DIR})

set(modules "")
FOREACH(subdir ${SUBDIRS})
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${subdir}/CMakeLists.txt")
    add_subdirectory(${subdir})
    list(APPEND modules ${PROJECT_NAME})
    set_target_properties(${PROJECT_NAME} PROPERTIES
         LIBRARY_OUTPUT_DIRECTORY ${modsdir})
    set_target_properties(${PROJECT_NAME} PROPERTIES EXCLUDE_FROM_ALL true)
    set_target_properties(${PROJECT_NAME} PROPERTIES PREFIX "")
  endif()
ENDFOREACH()

add_custom_target(modules ALL DEPENDS ${modules})
install(DIRECTORY ${modsdir} LIBRARY DESTINATION ${INSTALL_LIBDIR} OPTIONAL)
