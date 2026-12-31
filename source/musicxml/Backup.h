#pragma once

#include "core/Score.h"

#include <wx/string.h>

#include <memory>
#include <vector>

class wxSingleInstanceChecker;

/// @brief A copy of the score being edited, in case the program does not end properly.
///
/// It is a usual MusicXML file next to the one of the user, such as "song.autosave.musicxml" for
/// "song.musicxml". A copy that already exists is never overwritten, so a second one is called
/// "song 2.autosave.musicxml". Other running programs notice which copies are in use.
class Backup
{
public:
    /// @brief Prepares the copies. There is none at first.
    /// @param folder Where to keep those of scores without a file, and those that cannot be
    ///               written next to their file.
    explicit Backup(wxString folder);

    Backup(const Backup&) = delete;            ///< Not copyable.
    Backup(Backup&&) = delete;                 ///< Not movable.
    Backup& operator=(const Backup&) = delete; ///< Not copyable.
    Backup& operator=(Backup&&) = delete;      ///< Not movable.

    /// @brief Ends the use of the copy, which stays there.
    ~Backup();

    /// @brief Tells copies from other files.
    /// @param path Path of a file.
    /// @return True if it has the name of a copy.
    static bool isCopy(const wxString& path);

    /// @brief Finds copies that were left behind.
    /// @param known Paths where there may be some, apart from the folder for all scores.
    /// @return Those that exist and that no running program uses, the newest one first.
    std::vector<wxString> find(const std::vector<wxString>& known) const;

    /// @brief Finds copies next to a file that were left behind.
    /// @param original Path of the file.
    /// @return Those with later changes than the file, the newest one first.
    std::vector<wxString> findFor(const wxString& original) const;

    /// @brief Finds the file that a copy belongs to.
    /// @param copy   Path of the copy.
    /// @param stored The file as written in the copy, which may have been moved since.
    /// @return Its path; empty if it is not there.
    static wxString originalOf(const wxString& copy, const wxString& stored);

    /// @brief Goes on with a copy that was left behind.
    /// @param path Path of the copy.
    /// @return False if another program uses it, or if it is not there.
    bool adopt(const wxString& path);

    /// @brief Writes the copy, instead of the last one of this object.
    /// @param score    The score.
    /// @param original Path of its file; empty if there is none.
    /// @return False if it could not be written.
    bool write(const Score& score, const wxString& original);

    /// @brief Removes the copy, if there is one.
    void remove();

    /// @brief Tells where the copy is.
    /// @return Its path; empty if there is none.
    const wxString& path() const { return m_path; }

private:
    /// @brief Writes a new copy under a name that is free.
    /// @param score    The score.
    /// @param original Path of its file.
    /// @param folder   Folder for the copy.
    /// @param name     Name of the copy, without the extension.
    /// @return False if it could not be written.
    bool create(const Score& score, const wxString& original, const wxString& folder,
                const wxString& name);

    /// @brief Removes those copies from a list that are in use, and sorts the others.
    /// @param paths Paths of files, which may not exist.
    /// @return The rest, without repetitions, the newest one first.
    std::vector<wxString> leftBehind(const std::vector<wxString>& paths) const;

    wxString m_folder; ///< Folder for scores without a file.
    wxString m_path;   ///< Path of the copy; empty if there is none.
    std::unique_ptr<wxSingleInstanceChecker> m_lock; ///< Shows that the copy is in use.
};
