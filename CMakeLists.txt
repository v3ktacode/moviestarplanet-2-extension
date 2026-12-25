cmake_minimum_required(VERSION 3.16)
project(ugc_salt_extractor LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(content
    src/main.cpp
    src/hooks.cpp
    src/js_bridge.cpp
    src/pipeline.cpp
    src/salt_extraction.cpp
    src/unity_containers.cpp
    src/serialized_file.cpp
    src/type_tree.cpp
    src/common_strings.cpp
    src/lz4.cpp
    src/sha256.cpp
    src/json_utils.cpp
    src/jwt.cpp
    src/bson_check.cpp
    src/session.cpp
    src/menu.cpp
    src/quests.cpp
    src/json_value.cpp
    src/bson_doc.cpp
    src/status.cpp
)

target_include_directories(content PRIVATE src)

target_link_options(content PRIVATE
    -lembind
    -sSINGLE_FILE=1
    -sWASM_ASYNC_COMPILATION=0
    -sDYNAMIC_EXECUTION=0
    -sENVIRONMENT=web
    -sALLOW_MEMORY_GROWTH=1
    -sEXPORTED_RUNTIME_METHODS=HEAPU8
)

set_target_properties(content PROPERTIES OUTPUT_NAME "content" SUFFIX ".js")
