# FabGL Emulator - the app bundle (launcher, monitor, speaker, keyboard, mouse, serial console)

set(APP_NAME "FabGL Emulator")

add_executable(FabGLEmulatorApp MACOSX_BUNDLE main.mm)
target_include_directories(FabGLEmulatorApp PRIVATE "${EMU_DIR}/common")
target_compile_options(FabGLEmulatorApp PRIVATE -fobjc-arc -Wall -Wno-unused-parameter)
target_link_libraries(FabGLEmulatorApp PRIVATE
  "-framework Cocoa" "-framework QuartzCore" "-framework AudioToolbox" "-framework Carbon" "-framework UniformTypeIdentifiers")
set_target_properties(FabGLEmulatorApp PROPERTIES
  OUTPUT_NAME "${APP_NAME}"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
  MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in"
  MACOSX_BUNDLE_BUNDLE_NAME "${APP_NAME}"
  MACOSX_BUNDLE_GUI_IDENTIFIER "org.fabglib.emulator"
  MACOSX_BUNDLE_BUNDLE_VERSION "2.0"
  MACOSX_BUNDLE_SHORT_VERSION_STRING "2.0"
  MACOSX_BUNDLE_COPYRIGHT "Copyright (c) 2019-2026 Fabrizio Di Vittorio")

set(APP_CONTENTS "${CMAKE_BINARY_DIR}/${APP_NAME}.app/Contents")

# boards (one executable per app) and their README + screenshots, in Resources/apps/<Category>/<Name>
# (a "console" marker file for the apps without a display). A separate target that runs at every build: POST_BUILD
# commands of the app ran only when the launcher itself was relinked, so the bundle kept old boards and resources.
set(EMU_BUNDLE_COMMANDS "")
set(EMU_BUNDLE_DEPENDS FabGLEmulatorApp)
foreach(app ${EMU_APPS})
  get_filename_component(name "${app}" NAME)
  list(APPEND EMU_BUNDLE_DEPENDS "app_${name}")
  list(APPEND EMU_BUNDLE_COMMANDS
    COMMAND ${CMAKE_COMMAND} -E make_directory "${APP_CONTENTS}/MacOS/boards" "${APP_CONTENTS}/Resources/apps/${app}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:app_${name}>" "${APP_CONTENTS}/MacOS/boards/${name}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${FABGL_ROOT}/apps/${app}/README.md" "${APP_CONTENTS}/Resources/apps/${app}/README.md")
  # CONFIGURE_DEPENDS: screenshots added after the first configure are found by the next build
  file(GLOB app_screenshots CONFIGURE_DEPENDS "${FABGL_ROOT}/apps/${app}/screenshots/*")
  if(app_screenshots)
    list(APPEND EMU_BUNDLE_COMMANDS
      COMMAND ${CMAKE_COMMAND} -E copy_directory "${FABGL_ROOT}/apps/${app}/screenshots" "${APP_CONTENTS}/Resources/apps/${app}/screenshots")
  endif()
  if("${app}" IN_LIST EMU_CONSOLE_APPS)
    list(APPEND EMU_BUNDLE_COMMANDS
      COMMAND ${CMAKE_COMMAND} -E touch "${APP_CONTENTS}/Resources/apps/${app}/console")
  endif()
endforeach()
add_custom_target(FabGLEmulatorBundle ALL ${EMU_BUNDLE_COMMANDS} VERBATIM)
add_dependencies(FabGLEmulatorBundle ${EMU_BUNDLE_DEPENDS})
