# The program with its windows.
add_executable(Rastralo WIN32 MACOSX_BUNDLE
  AboutDialog.cpp
  AppIcon.cpp
  DataFile.cpp
  HeadingDialog.cpp
  Help.cpp
  KeyNames.cpp
  LyricsDialog.cpp
  MainFrame.cpp
  OldSettings.cpp
  PageSetupDialog.cpp
  PianoPanel.cpp
  PianoSettings.cpp
  Ribbon.cpp
  ScorePrintout.cpp
  SheetView.cpp
  SoundSettings.cpp
  TransposeDialog.cpp
  VoiceBar.cpp
  VoicesDialog.cpp
  VolumesDialog.cpp
  Zoom.cpp
  main.cpp
)
set_target_properties(Rastralo PROPERTIES CXX_EXTENSIONS OFF)
target_link_libraries(Rastralo PRIVATE
  RastraloAudio RastraloLayout RastraloMusicXml RastraloCore
  wx::ribbon wx::aui wx::html wx::core wx::base)
rastralo_enable_checks(Rastralo)

# The icon becomes a part of the program, and is updated when the drawing changes.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS icons/rastralo.svg)
file(READ icons/rastralo.svg RASTRALO_ICON_SVG)
configure_file(AppIconSvg.h.in generated/AppIconSvg.h @ONLY)
target_include_directories(Rastralo PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")

# The same goes for the version and the licences.
# Writes a text file as C++ strings, in pieces as Visual C++ only takes 16 KB at once.
function(rastralo_read_as_string file result)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${file}")
  file(READ "${file}" text)
  string(LENGTH "${text}" length)
  set(strings "")
  set(start 0)
  while(start LESS length)
    string(SUBSTRING "${text}" ${start} 8000 piece)
    string(APPEND strings "\n    R\"text(${piece})text\"")
    math(EXPR start "${start} + 8000")
  endwhile()
  set(${result} "${strings}" PARENT_SCOPE)
endfunction()
rastralo_read_as_string("${PROJECT_SOURCE_DIR}/../LICENSE" RASTRALO_LICENCE)
rastralo_read_as_string("${PROJECT_SOURCE_DIR}/../licenses.txt" RASTRALO_OTHER_LICENCES)
configure_file(AboutTexts.h.in generated/AboutTexts.h @ONLY)
configure_file(Version.h.in generated/Version.h @ONLY)

# Windows shows the icon and the version of the file. The icon is a copy of icons/rastralo.svg in
# all usual sizes, and has to be made again when the drawing changes.
if(WIN32)
  configure_file(windows/rastralo.rc.in generated/rastralo.rc @ONLY)
  target_sources(Rastralo PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated/rastralo.rc")
endif()

# The user help is a zip file with the pages. When it changes, the program is linked again, as only
# that copies the file.
set(help_file "${CMAKE_CURRENT_BINARY_DIR}/generated/help.htb")
file(GLOB help_pages RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/help" CONFIGURE_DEPENDS
     "help/*.html" "help/rastralo.hh?")
set(help_paths ${help_pages})
list(TRANSFORM help_paths PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/help/")
add_custom_command(OUTPUT "${help_file}"
  COMMAND ${CMAKE_COMMAND} -E tar cf "${help_file}" --format=zip -- ${help_pages}
  DEPENDS ${help_paths}
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/help"
  COMMENT "Packing the user help"
  VERBATIM)
target_sources(Rastralo PRIVATE "${help_file}")
set_property(TARGET Rastralo APPEND PROPERTY LINK_DEPENDS "${help_file}")

# Scores to try out. As with the help, the program is linked again to copy them.
set(demos_folder "${PROJECT_SOURCE_DIR}/../demos")
file(GLOB demos CONFIGURE_DEPENDS "${demos_folder}/*.musicxml")
set_property(TARGET Rastralo APPEND PROPERTY LINK_DEPENDS "${demos}")

# The program looks for the piano, the help and the demos next to itself.
add_custom_command(TARGET Rastralo POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          "${PIANO_SOUNDFONT}" "$<TARGET_FILE_DIR:Rastralo>/piano.sf2"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          "${help_file}" "$<TARGET_FILE_DIR:Rastralo>/help.htb"
  COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:Rastralo>/demos"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${demos} "$<TARGET_FILE_DIR:Rastralo>/demos")

# PDF export draws through Cairo on Linux, which wxGTK uses anyway. Windows has a printer for it.
if(UNIX AND NOT APPLE)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(CAIRO REQUIRED IMPORTED_TARGET cairo>=1.16 cairo-pdf)
  target_sources(Rastralo PRIVATE PdfExport.cpp PdfCairo.cpp)
  target_compile_definitions(Rastralo PRIVATE RASTRALO_HAS_PDF)
  target_link_libraries(Rastralo PRIVATE PkgConfig::CAIRO)
elseif(WIN32)
  target_sources(Rastralo PRIVATE PdfExport.cpp PdfPrinter.cpp PdfUpdate.cpp)
  target_compile_definitions(Rastralo PRIVATE RASTRALO_HAS_PDF)
  target_link_libraries(Rastralo PRIVATE winspool)
endif()

# "cmake --install <folder>" puts the program into the system, or somewhere else with --prefix.
set(licences "${PROJECT_SOURCE_DIR}/../LICENSE" "${PROJECT_SOURCE_DIR}/../licenses.txt")
if(UNIX AND NOT APPLE)
  include(GNUInstallDirs)
  # Commands usually have small letters, unlike the program in the build folder.
  install(PROGRAMS "$<TARGET_FILE:Rastralo>" DESTINATION "${CMAKE_INSTALL_BINDIR}"
          RENAME rastralo)
  # CMake only does this itself for programs that keep their name.
  install(CODE "if(CMAKE_INSTALL_DO_STRIP)
    execute_process(COMMAND \"${CMAKE_STRIP}\"
      \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}/rastralo\")
  endif()")
  # The program looks for the piano, the help and the demos in ../share/rastralo.
  install(FILES "${PIANO_SOUNDFONT}" DESTINATION "${CMAKE_INSTALL_DATADIR}/rastralo"
          RENAME piano.sf2)
  install(FILES "${help_file}" DESTINATION "${CMAKE_INSTALL_DATADIR}/rastralo")
  install(FILES ${demos} DESTINATION "${CMAKE_INSTALL_DATADIR}/rastralo/demos")
  # Debian expects the licence in a file called "copyright".
  file(READ "${PROJECT_SOURCE_DIR}/../LICENSE" licence)
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/generated/copyright"
       "${licence}\nThe licences of the other components are in licenses.txt in the same folder.\n")
  install(FILES ${licences} "${CMAKE_CURRENT_BINARY_DIR}/generated/copyright"
          DESTINATION "${CMAKE_INSTALL_DATADIR}/doc/rastralo")
  install(FILES linux/rastralo.desktop DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
  install(FILES linux/rastralo.xml DESTINATION "${CMAKE_INSTALL_DATADIR}/mime/packages")
  install(FILES icons/rastralo.svg
          DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps")
elseif(WIN32)
  # Everything lies in the folder of the program.
  install(TARGETS Rastralo RUNTIME DESTINATION .)
  install(FILES "${PIANO_SOUNDFONT}" DESTINATION . RENAME piano.sf2)
  install(FILES "${help_file}" DESTINATION .)
  install(FILES ${demos} DESTINATION demos)
  install(FILES ${licences} DESTINATION .)
endif()
