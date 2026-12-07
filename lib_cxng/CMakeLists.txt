project(lib_cxng C)

if(LEDGER_DEVICE_BUILD)
    # On device the OS provides the cryptography: only the RSA implementation is built.
    set(CXNG_SOURCES
        ${CMAKE_CURRENT_SOURCE_DIR}/src/cx_rsa.c
        ${CMAKE_CURRENT_SOURCE_DIR}/src/cx_pkcs1.c
        ${CMAKE_CURRENT_SOURCE_DIR}/src/cx_ram.c
    )
else()
    file(GLOB CXNG_SOURCES CONFIGURE_DEPENDS
        ${CMAKE_CURRENT_SOURCE_DIR}/src/*.c
    )
endif()

add_library(${PROJECT_NAME} STATIC ${CXNG_SOURCES})

target_include_directories(${PROJECT_NAME} PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(${PROJECT_NAME} PUBLIC ledger::sdk-headers ledger::target-profile ledger::compile-options)
