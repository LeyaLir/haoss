project(haoss)

configure_file(common.in "${CMAKE_CURRENT_SOURCE_DIR}/common.h")

add_executable(haoss main.c inifiles.c daemonize.c)

target_include_directories(haoss PUBLIC ${haossapi_SOURCE_DIR})
target_link_libraries(haoss haossevents haossapi dl)

if(NOT CMAKE_THREAD_LIBS_INIT)
  find_package(Threads REQUIRED)
  if(THREADS_HAVE_PTHREAD_ARG)
    target_compile_options(PUBLIC my_app "-pthread")
  endif()
  if(CMAKE_THREAD_LIBS_INIT)
    target_link_libraries(haoss "${CMAKE_THREAD_LIBS_INIT}")
  endif()
endif()

install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION ${INSTALL_BINDIR})
