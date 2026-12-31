# The target "package" makes the setup for Windows, an .msi file.
FetchContent_Declare(
  wix
  URL      https://github.com/wixtoolset/wix3/releases/download/wix3141rtm/wix314-binaries.zip
  URL_HASH SHA256=6ac824e1642d6f7277d0ed7ea09411a508f6116ba6fae0aa5f2c7daa2ff43d31
)
FetchContent_MakeAvailable(wix)

set(CPACK_GENERATOR WIX)
set(CPACK_WIX_ROOT "${wix_SOURCE_DIR}")
# The setup and the list of installed apps show this name.
set(CPACK_PACKAGE_NAME "Rastralo ${RASTRALO_VERSION_TEXT}")
set(CPACK_PACKAGE_VENDOR "Moritz Aleithe")
# Windows only takes numbers here. A setup with the same or a later version replaces the program.
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_FILE_NAME "Rastralo-${RASTRALO_VERSION_TEXT}-x64")
set(CPACK_PACKAGE_INSTALL_DIRECTORY Rastralo)

# Never change this: it tells Windows that all versions are the same program.
set(CPACK_WIX_UPGRADE_GUID "E9D91D33-9C02-45CA-8D12-A95B87CECADB")
set(CPACK_WIX_INSTALL_SCOPE perMachine)
# Replaces all files. Otherwise, Windows keeps a program with the same version, even if it differs.
set(CPACK_WIX_PROPERTY_REINSTALLMODE amus)
set(CPACK_WIX_PRODUCT_ICON "${CMAKE_CURRENT_SOURCE_DIR}/app/windows/rastralo.ico")

# The setup only shows licences from files with a known ending. Not with configure_file(): app already
# watches the licence for changes, and Ninja does not accept it twice under different paths.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE" licence)
file(WRITE "${CMAKE_BINARY_DIR}/LICENSE.txt" "${licence}")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_BINARY_DIR}/LICENSE.txt")

set(CPACK_WIX_EXTRA_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/app/windows/FileTypes.wxs"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/windows/StartMenu.wxs")
set(CPACK_WIX_PATCH_FILE "${CMAKE_CURRENT_SOURCE_DIR}/app/windows/SetupPatch.xml")
include(CPack)
