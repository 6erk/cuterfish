cmake_minimum_required(VERSION 3.16)

project(cutefish-sddm-theme)

set(THEME_DIR /usr/share/sddm/themes/cutefish)

install(FILES
    Main.qml
    Glass.qml
    MorphText.qml
    ContourGlow.qml
    RectangularShadow.qml
    I18n.js
    config.js
    liquidglass.frag.qsb
    glasstext.frag.qsb
    contourglow.frag.qsb
    theme.conf
    metadata.desktop
    screenshot.png
    DESTINATION ${THEME_DIR})

install(FILES
    liquidglass.frag
    glasstext.frag
    contourglow.frag
    DESTINATION ${THEME_DIR}/shaders)

install(DIRECTORY fonts DESTINATION ${THEME_DIR})
install(PROGRAMS cutefish-greeter-sync DESTINATION /usr/local/bin)
