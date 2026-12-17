project(mod_foo)
set(PROJECT_NAME ${PROJECT_NAME} PARENT_SCOPE)

add_library(${PROJECT_NAME} MODULE main.c)

target_link_libraries(${PROJECT_NAME} haossapi)


