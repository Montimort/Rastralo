# Arranges and draws the music, for the screen as well as for paper.
add_library(RastraloLayout STATIC
  Glyphs.cpp
  PageLayout.cpp
  ScoreLayout.cpp
)
target_link_libraries(RastraloLayout PUBLIC RastraloCore wx::core wx::base)
# Static wxGTK calls Xlib directly but does not propagate the dependency.
if(UNIX AND NOT APPLE)
  target_link_libraries(RastraloLayout PUBLIC X11::X11)
endif()
rastralo_enable_checks(RastraloLayout)
