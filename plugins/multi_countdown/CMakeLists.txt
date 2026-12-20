# SPDX-License-Identifier: GPL-3.0-or-later
project(multi_countdown VERSION 0.1.0 LANGUAGES CXX)

qt_add_plugin(${PROJECT_NAME} CLASS_NAME MultiCountdownPluginFactory
    multi_countdown_plugin.cpp
    multi_countdown_plugin.hpp
)

set_clock_plugin_common_properties(${PROJECT_NAME})
target_link_libraries(${PROJECT_NAME} PRIVATE PluginCore SkinEngine ClockCommon Qt6::Widgets Qt6::Multimedia QHotkey::QHotkey)
configure_file(${PROJECT_NAME}.json.in ${PROJECT_NAME}.json @ONLY)
target_win_deploy_qt(${PROJECT_NAME} "plugins/${PROJECT_NAME}.dll")
