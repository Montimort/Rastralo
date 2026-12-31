#include "app/SoundSettings.h"

#include <wx/config.h>

#include <algorithm>

SoundSettings SoundSettings::load()
{
    const wxConfigBase* config = wxConfigBase::Get();
    SoundSettings s;
    s.onEntry = config->ReadBool("Sound/OnEntry", s.onEntry);
    s.onSelection = config->ReadBool("Sound/OnSelection", s.onSelection);
    s.volume = std::clamp(static_cast<int>(config->ReadLong("Sound/Volume", s.volume)), 0, 100);
    s.allVoices = config->ReadBool("Sound/AllVoices", s.allVoices);
    s.loudness = config->ReadBool("Sound/Loudness", s.loudness);
    s.jumps = config->ReadBool("Sound/Jumps", s.jumps);
    return s;
}

void SoundSettings::save() const
{
    // Written to disk when the program ends.
    wxConfigBase* config = wxConfigBase::Get();
    config->Write("Sound/OnEntry", onEntry);
    config->Write("Sound/OnSelection", onSelection);
    config->Write("Sound/Volume", static_cast<long>(volume));
    config->Write("Sound/AllVoices", allVoices);
    config->Write("Sound/Loudness", loudness);
    config->Write("Sound/Jumps", jumps);
}
