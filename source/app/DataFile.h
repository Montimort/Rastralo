#pragma once

#include <wx/string.h>

/// @brief Finds a file or folder that belongs to the program, such as the recorded piano.
///
/// It lies next to the program, or in share/rastralo if the program is installed on Linux.
/// @param name Name of the file or folder.
/// @return Its path; next to the program if there is none.
wxString dataPath(const wxString& name);
