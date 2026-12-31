# "cpack" in the build folder makes the package for Debian, Ubuntu and similar systems.
set(RASTRALO_MAINTAINER "Moritz Aleithe <26870596+Montimort@users.noreply.github.com>" CACHE STRING
    "Who looks after the package, as in \"Name <address>\"; everybody can read it")

set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGE_NAME rastralo)
# The ~ makes it older than the final version, which then replaces it. With two of them, "dev" is also
# older than "beta".
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
if(RASTRALO_VERSION_SUFFIX STREQUAL "dev")
  string(APPEND CPACK_PACKAGE_VERSION "~~dev")
elseif(RASTRALO_VERSION_SUFFIX)
  string(APPEND CPACK_PACKAGE_VERSION "~${RASTRALO_VERSION_SUFFIX}")
endif()
set(CPACK_PACKAGE_CONTACT "${RASTRALO_MAINTAINER}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Editor for sheet music, version ${RASTRALO_VERSION_TEXT}")
set(CPACK_DEBIAN_PACKAGE_DESCRIPTION
"Rastralo writes, plays and prints sheet music with up to 64 voices. Notes
are entered with the computer keyboard or on a piano on the screen. It opens
and saves MusicXML files, and exports PDF files.")
set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
set(CPACK_STRIP_FILES ON)
set(CPACK_INSTALL_DEFAULT_DIRECTORY_PERMISSIONS
    OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)

set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_SECTION sound)
# The name of the program until it was renamed. Installing this package removes the old one.
set(CPACK_DEBIAN_PACKAGE_CONFLICTS partitura)
set(CPACK_DEBIAN_PACKAGE_REPLACES partitura)
# Finds the packages of the libraries that the program is linked to.
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
# miniaudio only looks for these when the program runs. One of them is enough for sound.
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "libpulse0 | libasound2")
include(CPack)
