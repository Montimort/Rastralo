#include "app/PianoSettings.h"

#include <wx/config.h>

PianoSettings PianoSettings::load()
{
    const wxConfigBase* config = wxConfigBase::Get();
    PianoSettings s;
    s.names = config->ReadBool("Piano/Names", s.names);
    s.notes = config->ReadBool("Piano/Notes", s.notes);
    s.allKeys = config->ReadBool("Piano/AllKeys", s.allKeys);
    return s;
}

void PianoSettings::save() const
{
    // Written to disk when the program ends.
    wxConfigBase* config = wxConfigBase::Get();
    config->Write("Piano/Names", names);
    config->Write("Piano/Notes", notes);
    config->Write("Piano/AllKeys", allKeys);
}
