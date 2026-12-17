project(mod_hanter)
set(PROJECT_NAME ${PROJECT_NAME} PARENT_SCOPE)

add_library(${PROJECT_NAME} MODULE main.c)

target_include_directories(${PROJECT_NAME} PUBLIC ${haoss_SOURCE_DIR})

target_link_libraries(${PROJECT_NAME} haosshanter)
target_link_libraries(${PROJECT_NAME} haossapi)


