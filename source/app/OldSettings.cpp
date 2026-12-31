#include "app/OldSettings.h"

#include <wx/confbase.h>

#include <vector>

namespace
{
constexpr const char* kDone = "/TookOverPartitura"; ///< Setting that tells that this is done.

/// @brief Copies a group of settings with all groups in it.
/// @param from  Where to read.
/// @param to    Where to write.
/// @param group Path of the group, with a slash at the end.
void copyGroup(wxConfigBase& from, wxConfigBase& to, const wxString& group)
{
    from.SetPath(group);
    wxString name;
    long index = 0;
    for (bool found = from.GetFirstEntry(name, index); found;
         found = from.GetNextEntry(name, index))
    {
        // Windows keeps numbers apart from text.
        if (from.GetEntryType(name) == wxConfigBase::Type_Integer)
            to.Write(group + name, from.ReadLong(name, 0));
        else
            to.Write(group + name, from.Read(name, wxString()));
    }

    std::vector<wxString> inside;
    for (bool found = from.GetFirstGroup(name, index); found;
         found = from.GetNextGroup(name, index))
        inside.push_back(group + name + "/");
    for (const wxString& each : inside)
        copyGroup(from, to, each);
}
} // namespace

void takeOverOldSettings(wxConfigBase& old, wxConfigBase& current)
{
    if (current.HasEntry(kDone))
        return;
    old.SetExpandEnvVars(false); // a path may contain a $
    copyGroup(old, current, "/");
    current.Write(kDone, true);
    current.Flush();
}
