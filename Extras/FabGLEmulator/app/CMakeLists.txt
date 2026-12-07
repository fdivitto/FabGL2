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
# (a "console" marker file for the apps without a display)
foreach(app ${EMU_APPS})
  get_filename_component(name "${app}" NAME)
  add_dependencies(FabGLEmulatorApp "app_${name}")
  add_custom_command(TARGET FabGLEmulatorApp POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${APP_CONTENTS}/MacOS/boards" "${APP_CONTENTS}/Resources/apps/${app}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:app_${name}>" "${APP_CONTENTS}/MacOS/boards/${name}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${FABGL_ROOT}/apps/${app}/README.md" "${APP_CONTENTS}/Resources/apps/${app}/README.md"
    VERBATIM)
  if(IS_DIRECTORY "${FABGL_ROOT}/apps/${app}/screenshots")
    add_custom_command(TARGET FabGLEmulatorApp POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_directory "${FABGL_ROOT}/apps/${app}/screenshots" "${APP_CONTENTS}/Resources/apps/${app}/screenshots"
      VERBATIM)
  endif()
  if("${app}" IN_LIST EMU_CONSOLE_APPS)
    add_custom_command(TARGET FabGLEmulatorApp POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E touch "${APP_CONTENTS}/Resources/apps/${app}/console"
      VERBATIM)
  endif()
endforeach()
