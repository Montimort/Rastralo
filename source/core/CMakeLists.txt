# Score model and editing logic; deliberately free of wxWidgets.
add_library(RastraloCore STATIC
  Editor.cpp
  Lyrics.cpp
  Playback.cpp
  Score.cpp
)
target_include_directories(RastraloCore PUBLIC "${PROJECT_SOURCE_DIR}")
target_compile_features(RastraloCore PUBLIC cxx_std_17)
rastralo_enable_checks(RastraloCore)
