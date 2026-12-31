include(GoogleTest)

# Every test case becomes a test of its own for CTest.
function(rastralo_add_tests name source library)
  add_executable(${name} ${source})
  target_link_libraries(${name} PRIVATE ${library} GTest::gtest_main)
  rastralo_enable_checks(${name})
  gtest_discover_tests(${name})
endfunction()

rastralo_add_tests(RastraloTests ScoreTests.cpp RastraloCore)
rastralo_add_tests(RastraloMusicXmlTests MusicXmlTests.cpp RastraloMusicXml)
target_compile_definitions(RastraloMusicXmlTests PRIVATE
  DEMOS_FOLDER="${PROJECT_SOURCE_DIR}/../demos")
rastralo_add_tests(RastraloBackupTests BackupTests.cpp RastraloMusicXml)
rastralo_add_tests(RastraloPianoSynthTests PianoSynthTests.cpp RastraloAudio)
target_compile_definitions(RastraloPianoSynthTests PRIVATE
  PIANO_SOUNDFONT="${PIANO_SOUNDFONT}")
rastralo_add_tests(RastraloPlaybackTests PlaybackTests.cpp RastraloCore)
rastralo_add_tests(RastraloPageLayoutTests PageLayoutTests.cpp RastraloLayout)
rastralo_add_tests(RastraloHelpTests HelpTests.cpp RastraloCore)
target_compile_definitions(RastraloHelpTests PRIVATE
  HELP_FOLDER="${PROJECT_SOURCE_DIR}/app/help")
# The windows are not in a library, but this file does not need them.
rastralo_add_tests(RastraloOldSettingsTests OldSettingsTests.cpp RastraloMusicXml)
target_sources(RastraloOldSettingsTests PRIVATE "${PROJECT_SOURCE_DIR}/app/OldSettings.cpp")
