# Reading and writing files.
add_library(RastraloMusicXml STATIC Backup.cpp MusicXml.cpp)
target_link_libraries(RastraloMusicXml PUBLIC RastraloCore wx::xml wx::base)
rastralo_enable_checks(RastraloMusicXml)
