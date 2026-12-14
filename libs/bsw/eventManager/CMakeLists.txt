add_library(eventManager src/eventManager/EventManager.cpp)

target_include_directories(eventManager PUBLIC include)

target_link_libraries(eventManager PUBLIC etl)