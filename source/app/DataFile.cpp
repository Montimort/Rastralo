#include "app/DataFile.h"

#include <wx/filename.h>
#include <wx/stdpaths.h>

wxString dataPath(const wxString& name)
{
    const wxString folder = wxPathOnly(wxStandardPaths::Get().GetExecutablePath());
    wxFileName file(folder, name);
#ifdef __UNIX__
    // Relative to the program, as it may be installed in /usr, /usr/local or ~/.local.
    wxFileName installed(folder + "/../share/rastralo", name);
    installed.Normalize(wxPATH_NORM_DOTS);
    if (!file.Exists() && installed.Exists())
        file = installed;
#endif
    return file.GetFullPath();
}
