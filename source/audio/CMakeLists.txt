# Plays notes with the recorded piano.
add_library(RastraloAudio STATIC
  AudioLibraries.c
  AudioPlayer.cpp
  PianoSynth.cpp
)
target_include_directories(RastraloAudio SYSTEM PRIVATE ${tsf_SOURCE_DIR} ${miniaudio_SOURCE_DIR})
# Only playback is needed, and a device that discards the sound would be misleading.
target_compile_definitions(RastraloAudio PRIVATE
  MA_NO_DECODING MA_NO_ENCODING MA_NO_GENERATION MA_NO_RESOURCE_MANAGER MA_NO_NODE_GRAPH
  MA_NO_ENGINE MA_NO_NULL)
target_link_libraries(RastraloAudio PUBLIC RastraloCore)
target_link_libraries(RastraloAudio PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
if(UNIX)
  target_link_libraries(RastraloAudio PRIVATE m)
endif()
rastralo_enable_checks(RastraloAudio)
