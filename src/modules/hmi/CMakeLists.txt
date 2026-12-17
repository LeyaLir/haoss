project(mod_hmi)
set(PROJECT_NAME ${PROJECT_NAME} PARENT_SCOPE)

add_library(${PROJECT_NAME} MODULE main.c)

if(NOT (IS_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/web"))
  if(NOT Subversion_FOUND)
    find_package(Subversion 1.6)
  endif()
  if(Subversion_FOUND)
    execute_process(COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/gethmi")
  endif()
endif()

if(NOT MHD_LIBRARIES)
  find_package(MHD REQUIRED)
  if(MHD_LIBRARIES)
    target_link_libraries(${PROJECT_NAME} ${MHD_LIBRARIES})
  endif()
endif()

if(NOT MAGIC_LIBRARY)
  find_package(MAGIC)
  if(MAGIC_LIBRARY)
    target_link_libraries(${PROJECT_NAME} ${MAGIC_LIBRARY})
  endif()
endif()

target_link_libraries(${PROJECT_NAME} haossapi)

if(IS_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/web")
  install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/web" DESTINATION "${INSTALL_DATADIR}")
endif()