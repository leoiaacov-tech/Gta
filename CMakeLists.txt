cmake_minimum_required(VERSION 3.5)
project(MundoAbierto C)

add_executable(${PROJECT_NAME} main.c)

target_link_libraries(${PROJECT_NAME} PRIVATE
    pspdisplay
    pspge
    pspgu
    pspgum
    pspctrl
    m
)

create_pbp_file(
    TARGET ${PROJECT_NAME}
    ICON_PATH NULL
    BACKGROUND_PATH NULL
    PREVIEW_PATH NULL
    TITLE "Mundo Abierto"
    VERSION 01.00
)
