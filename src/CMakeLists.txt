include_directories(include)

install(DIRECTORY include/ DESTINATION ${INSTALL_INCLUDEDIR})

ADD_SUBDIRECTORY(lib)
ADD_SUBDIRECTORY(core)
ADD_SUBDIRECTORY(modules)


