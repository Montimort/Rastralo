/// @file
/// @brief Tests for the copies of scores that were not saved.

#include "core/Editor.h"
#include "musicxml/Backup.h"
#include "musicxml/MusicXml.h"

#include <gtest/gtest.h>

#include <wx/datetime.h>
#include <wx/filename.h>
#include <wx/init.h>

#include <vector>

#ifdef __UNIX__
#include <sys/wait.h>
#include <unistd.h>
#endif

using Paths = std::vector<wxString>;

/// @brief Has two empty folders for each test: one for music, and one for scores without a file.
class BackupTest : public testing::Test
{
protected:
    /// @brief Creates the folders within the one for temporary files.
    void SetUp() override
    {
        ASSERT_TRUE(m_wx.IsOk());
        m_marker = wxFileName::CreateTempFileName("rastralo-test");
        ASSERT_FALSE(m_marker.empty());
        m_root = m_marker + "-folder";
        ASSERT_TRUE(wxFileName::Mkdir(m_root));
        ASSERT_TRUE(wxFileName::Mkdir(m_root + "/music"));
        ASSERT_TRUE(wxFileName::Mkdir(m_root + "/documents"));
    }

    /// @brief Removes the folders.
    void TearDown() override
    {
        if (!m_root.empty())
            wxFileName::Rmdir(m_root, wxPATH_RMDIR_RECURSIVE);
        if (!m_marker.empty())
            wxRemoveFile(m_marker);
    }

    /// @brief Finds the place of a file.
    /// @param name Name with its folder, "music" or "documents".
    /// @return The path.
    wxString at(const wxString& name) const
    {
        return wxFileName(m_root + "/" + name).GetFullPath();
    }

    /// @brief Creates a score.
    /// @param key MIDI number of its only note.
    /// @return The score.
    static Score scoreWith(int key)
    {
        Editor editor;
        editor.pressKey(key);
        return editor.score();
    }

    /// @brief Changes the age of a file.
    /// @param path    Path of the file.
    /// @param minutes How long ago it was written.
    static void setAge(const wxString& path, int minutes)
    {
        const wxDateTime time = wxDateTime::Now() - wxTimeSpan::Minutes(minutes);
        ASSERT_TRUE(wxFileName(path).SetTimes(nullptr, &time, nullptr));
    }

private:
    wxInitializer m_wx; ///< Prepares wxWidgets.
    wxString m_marker;  ///< A file that keeps the name of the folder free.
    wxString m_root;    ///< Path of the folder with the other two.
};

TEST_F(BackupTest, NextToOriginal)
{
    const wxString original = at(wxString::FromUTF8("music/\xc3\x9c" "bung & 1.xml"));
    const wxString copy = at(wxString::FromUTF8("music/\xc3\x9c" "bung & 1.autosave.musicxml"));
    ASSERT_TRUE(musicxml::save(scoreWith(60), original));
    {
        Backup backup(at("documents"));
        ASSERT_TRUE(backup.write(scoreWith(62), original));
        ASSERT_TRUE(backup.write(scoreWith(64), original)); // instead of the first one
        EXPECT_EQ(backup.path(), copy);
        EXPECT_TRUE(backup.find({copy}).empty()); // its own one is in use
    }
    EXPECT_TRUE(Backup::isCopy(copy));
    EXPECT_FALSE(Backup::isCopy(original));

    // Left behind by a program that was not able to remove it
    Backup backup(at("documents"));
    EXPECT_EQ(backup.find({copy, copy, at("music/missing.autosave.musicxml")}), Paths{copy});
    EXPECT_EQ(backup.findFor(original), Paths{copy});
    const musicxml::ImportResult result = musicxml::load(copy);
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_EQ(result.score.voices[0].events, scoreWith(64).voices[0].events);
    EXPECT_EQ(Backup::originalOf(copy, result.original), original);
    ASSERT_TRUE(backup.adopt(copy));
    ASSERT_TRUE(backup.write(scoreWith(65), original));
    EXPECT_EQ(backup.path(), copy);

    backup.remove();
    EXPECT_FALSE(wxFileExists(copy));
    EXPECT_TRUE(wxFileExists(original));
    EXPECT_TRUE(backup.path().empty());
    backup.remove(); // no harm in that
    EXPECT_FALSE(backup.adopt(copy));
    EXPECT_TRUE(musicxml::load(original).original.empty());
}

TEST_F(BackupTest, WithoutOriginal)
{
    const wxString first = at("documents/Untitled.autosave.musicxml");
    const wxString second = at("documents/Untitled 2.autosave.musicxml");
    ASSERT_TRUE(Backup(at("documents")).write(scoreWith(60), ""));
    // One that was left behind is never overwritten.
    ASSERT_TRUE(Backup(at("documents")).write(scoreWith(62), ""));
    ASSERT_TRUE(wxFileExists(second));
    setAge(first, 5);
    const Backup backup(at("documents"));
    EXPECT_EQ(backup.find({}), (Paths{second, first})); // the newest one first
    setAge(second, 10);
    EXPECT_EQ(backup.find({second}), (Paths{first, second}));
    EXPECT_TRUE(Backup::originalOf(first, musicxml::load(first).original).empty());
}

TEST_F(BackupTest, OutdatedCopy)
{
    const wxString original = at("music/song.musicxml");
    ASSERT_TRUE(musicxml::save(scoreWith(60), original));
    Backup old(at("documents"));
    ASSERT_TRUE(old.write(scoreWith(62), original));
    const wxString copy = old.path();
    ASSERT_NO_FATAL_FAILURE(setAge(copy, 5));
    EXPECT_TRUE(Backup(at("documents")).findFor(original).empty());
}

TEST_F(BackupTest, OriginalNotThere)
{
    // The folder is gone, for example with a USB stick, so the other one is used.
    Backup backup(at("documents"));
    const wxString original = at("missing/song.musicxml");
    ASSERT_TRUE(backup.write(scoreWith(60), original));
    EXPECT_EQ(backup.path(), at("documents/song.autosave.musicxml"));
    const wxString stored = musicxml::load(backup.path()).original;
    EXPECT_EQ(stored, original);
    EXPECT_TRUE(Backup::originalOf(backup.path(), stored).empty());

    // Moved together with its copy, or only the copy was somewhere else
    ASSERT_TRUE(musicxml::save(scoreWith(60), at("music/song.musicxml")));
    EXPECT_EQ(Backup::originalOf(at("music/song.autosave.musicxml"), stored),
              at("music/song.musicxml"));
    EXPECT_EQ(Backup::originalOf(backup.path(), at("music/song.musicxml")),
              at("music/song.musicxml"));

    Backup nowhere(at("also missing"));
    EXPECT_FALSE(nowhere.write(scoreWith(60), original));
    EXPECT_TRUE(nowhere.path().empty());
}

#ifdef __UNIX__
TEST_F(BackupTest, SeveralPrograms)
{
    /// @brief Runs something in another process, which then ends without cleaning up.
    const auto elsewhere = [](const auto& check) {
        const pid_t other = fork();
        if (other == 0)
            _exit(check() ? 0 : 1);
        int status = -1;
        return waitpid(other, &status, 0) == other && status == 0;
    };
    const wxString original = at("music/song.musicxml");
    ASSERT_TRUE(musicxml::save(scoreWith(60), original));
    Backup backup(at("documents"));
    ASSERT_TRUE(backup.write(scoreWith(62), original));

    // Another program leaves the copy alone while this one is running.
    const wxString second = at("music/song 2.autosave.musicxml");
    EXPECT_TRUE(elsewhere([&] {
        Backup other(at("documents"));
        return other.findFor(original).empty() && !other.adopt(backup.path())
               && other.write(scoreWith(64), original) && other.path() == second;
    }));
    // That one crashed, so the next one finds what it left behind.
    EXPECT_TRUE(elsewhere([&] {
        Backup other(at("documents"));
        return other.findFor(original) == Paths{second} && other.adopt(second);
    }));
}
#endif
