file(GLOB UI_SOURCES ui/*.c)

set(srcs main.c lvgl_adapter_init.c protocol.c uart_adapter.c cjk_font.c ${UI_SOURCES})

# cjk_22.c 由 LVGL 在线字体转换器生成，如果存在则编译
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cjk_22.c")
    list(APPEND srcs cjk_22.c)
endif()

idf_component_register(
    SRCS ${srcs}
    INCLUDE_DIRS . ui)
