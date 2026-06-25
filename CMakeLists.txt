cmake_minimum_required(VERSION 3.5)

project(led_and_sw LANGUAGES C)

add_executable(led_and_sw helloworld.c)

set(INSTALL_DESTDIR "/tmp")

install(TARGETS led_and_sw
    RUNTIME DESTINATION "${INSTALL_DESTDIR}"
    BUNDLE DESTINATION "${INSTALL_DESTDIR}"
    LIBRARY DESTINATION "${INSTALL_DESTDIR}"
)
