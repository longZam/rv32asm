cmake_minimum_required(VERSION 3.13)
project(rv32asm C)

enable_testing()

set(CMAKE_C_STANDARD 23)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

# 1. src/ 내 모든 .c 파일 수집 후 main.c 제외
file(GLOB_RECURSE SRC CONFIGURE_DEPENDS "src/*.c")
list(REMOVE_ITEM SRC "${CMAKE_CURRENT_SOURCE_DIR}/src/main.c")

# 2. 메인 실행 파일 생성
add_executable(program src/main.c)
target_include_directories(program PRIVATE include)

# 3. main.c 외 다른 소스 파일이 있을 때만 코어 라이브러리 생성
if(SRC)
    add_library(rv32asm_core STATIC ${SRC})
    target_include_directories(rv32asm_core PUBLIC include)
    target_link_libraries(program PRIVATE rv32asm_core)
endif()

# 4. tests/ 디렉토리 내 모든 테스트 파일 일괄 등록
file(GLOB_RECURSE TEST_FILES CONFIGURE_DEPENDS "tests/*.c")

foreach(TEST_FILE ${TEST_FILES})
    get_filename_component(TEST_NAME ${TEST_FILE} NAME_WE)

    add_executable(${TEST_NAME} ${TEST_FILE})
    target_include_directories(${TEST_NAME} PRIVATE include)

    if(TARGET rv32asm_core)
        target_link_libraries(${TEST_NAME} PRIVATE rv32asm_core)
    endif()

    add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME})
endforeach()