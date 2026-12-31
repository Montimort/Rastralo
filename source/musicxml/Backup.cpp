#include "musicxml/Backup.h"

#include "musicxml/MusicXml.h"

#include <wx/datetime.h>
#include <wx/dir.h>
#include <wx/filename.h>
#include <wx/log.h>
#include <wx/snglinst.h>
#include <wx/stdpaths.h>
#include <wx/utils.h>

#include <algorithm>
#include <cstdint>
#include <utility>

namespace
{
constexpr const char* kExtension = ".autosave.musicxml"; ///< End of the name of every copy.
constexpr int kMostNames = 99; ///< How many names to try for a copy.

/// @brief Builds the name of a copy.
/// @param folder Its folder.
/// @param name   Name of the score.
/// @param number Number of the copy, from 1.
/// @return The path.
wxString copyPath(const wxString& folder, const wxString& name, int number)
{
    const wxString numbered = number > 1 ? name + wxString::Format(" %d", number) : name;
    return wxFileName(folder, numbered + kExtension).GetFullPath();
}

/// @brief Marks a copy as being in use.
///
/// The system ends this together with the program, even if that crashes.
/// @param path Path of the copy.
/// @return The mark, or null if another program has it.
std::unique_ptr<wxSingleInstanceChecker> lock(const wxString& path)
{
    wxFileName file(path);
    file.MakeAbsolute();
    // The FNV-1a hash of the path, as the name of a lock must not contain folders.
    std::uint64_t hash = 14695981039346656037u;
    for (const char c : file.GetFullPath().utf8_string())
        hash = (hash ^ static_cast<unsigned char>(c)) * 1099511628211u;

    const wxLogNull quiet; // a mark left behind by a crash is no news for the user
    auto checker = std::make_unique<wxSingleInstanceChecker>();
    checker->Create("rastralo-" + wxGetUserId()
                        + wxString::Format("-%016llx", static_cast<unsigned long long>(hash)),
                    wxStandardPaths::Get().GetTempDir());
    if (checker->IsAnotherRunning())
        return nullptr;
    return checker;
}
} // namespace

Backup::Backup(wxString folder) : m_folder(std::move(folder)) {}

Backup::~Backup() = default;

bool Backup::isCopy(const wxString& path)
{
    return path.Lower().EndsWith(kExtension);
}

std::vector<wxString> Backup::leftBehind(const std::vector<wxString>& paths) const
{
    std::vector<wxString> found;
    for (const wxString& path : paths)
        if (path != m_path && std::find(found.begin(), found.end(), path) == found.end()
            && wxFileExists(path) && lock(path))
            found.push_back(path);
    std::sort(found.begin(), found.end(), [](const wxString& a, const wxString& b) {
        return wxFileModificationTime(a) > wxFileModificationTime(b);
    });
    return found;
}

std::vector<wxString> Backup::find(const std::vector<wxString>& known) const
{
    const wxLogNull quiet; // the folder may not be readable
    std::vector<wxString> paths = known;
    wxArrayString inFolder;
    if (wxDirExists(m_folder))
        wxDir::GetAllFiles(m_folder, &inFolder, wxString("*") + kExtension, wxDIR_FILES);
    paths.insert(paths.end(), inFolder.begin(), inFolder.end());
    return leftBehind(paths);
}

std::vector<wxString> Backup::findFor(const wxString& original) const
{
    const wxFileName file(original);
    std::vector<wxString> paths;
    for (int number = 1; number <= kMostNames; ++number)
        paths.push_back(copyPath(file.GetPath(), file.GetName(), number));
    std::vector<wxString> found = leftBehind(paths);
    const auto isOutdated = [&](const wxString& copy) {
        return wxFileModificationTime(copy) < wxFileModificationTime(original);
    };
    found.erase(std::remove_if(found.begin(), found.end(), isOutdated), found.end());
    return found;
}

wxString Backup::originalOf(const wxString& copy, const wxString& stored)
{
    if (stored.empty())
        return stored;
    // Next to the copy first, as both may have been moved together.
    wxString beside =
        wxFileName(wxPathOnly(copy), wxFileNameFromPath(stored)).GetFullPath();
    if (wxFileExists(beside))
        return beside;
    return wxFileExists(stored) ? stored : wxString();
}

bool Backup::adopt(const wxString& path)
{
    if (!wxFileExists(path))
        return false;
    auto mark = lock(path);
    if (!mark)
        return false;
    m_lock = std::move(mark);
    m_path = path;
    return true;
}

bool Backup::write(const Score& score, const wxString& original)
{
    const wxLogNull quiet; // the caller decides how to tell the user
    if (!m_path.empty() && musicxml::save(score, m_path, original))
        return true;
    const wxFileName file(original);
    return (!original.empty() && create(score, original, file.GetPath(), file.GetName()))
           || create(score, original, m_folder, original.empty() ? "Untitled" : file.GetName());
}

bool Backup::create(const Score& score, const wxString& original, const wxString& folder,
                    const wxString& name)
{
    if (!wxFileName::IsDirWritable(folder))
        return false;
    for (int number = 1; number <= kMostNames; ++number)
    {
        const wxString path = copyPath(folder, name, number);
        if (wxFileExists(path))
            continue;
        auto mark = lock(path);
        if (!mark || wxFileExists(path)) // another program may have been faster
            continue;
        if (!musicxml::save(score, path, original))
            return false;
        m_lock = std::move(mark);
        m_path = path;
        return true;
    }
    return false;
}

void Backup::remove()
{
    const wxLogNull quiet;
    if (!m_path.empty() && wxFileExists(m_path))
        wxRemoveFile(m_path);
    m_path.clear();
    m_lock.reset();
}
