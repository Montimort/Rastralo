/// @file
/// @brief Tests for taking over the settings from before the program was renamed.

#include "app/OldSettings.h"

#include <gtest/gtest.h>

#include <wx/fileconf.h>
#include <wx/init.h>
#include <wx/sstream.h>

/// @brief Settings that are only in memory.
class MemoryConfig : public wxFileConfig
{
public:
    /// @brief Reads the settings from a text.
    /// @param text The text, in the format of the file.
    explicit MemoryConfig(const wxString& text) : MemoryConfig(wxStringInputStream(text)) {}

private:
    /// @brief Reads the settings from a stream.
    /// @param stream The stream.
    explicit MemoryConfig(wxStringInputStream&& stream) : wxFileConfig(stream) {}
};

TEST(OldSettingsTest, CopiesAllGroupsOnce)
{
    const wxInitializer wx;
    ASSERT_TRUE(wx.IsOk());
    MemoryConfig old("PaperWidth=210\n[Autosave]\nCopy1=/music/$HOME/a.autosave.musicxml\n"
                     "[Help]\nhcX=5\n[Help/wxHtmlWindow]\nBorders=10\n");
    MemoryConfig current("");
    takeOverOldSettings(old, current);
    current.SetExpandEnvVars(false);
    EXPECT_EQ(current.ReadLong("/PaperWidth", 0), 210);
    EXPECT_EQ(current.Read("/Autosave/Copy1", ""), "/music/$HOME/a.autosave.musicxml");
    EXPECT_EQ(current.ReadLong("/Help/hcX", 0), 5);
    EXPECT_EQ(current.ReadLong("/Help/wxHtmlWindow/Borders", 0), 10);
    EXPECT_EQ(old.ReadLong("/PaperWidth", 0), 210);

    current.Write("/PaperWidth", 148L);
    takeOverOldSettings(old, current);
    EXPECT_EQ(current.ReadLong("/PaperWidth", 0), 148);
}

TEST(OldSettingsTest, NothingToTakeOver)
{
    const wxInitializer wx;
    ASSERT_TRUE(wx.IsOk());
    MemoryConfig old("");
    MemoryConfig current("");
    takeOverOldSettings(old, current);
    EXPECT_EQ(current.GetNumberOfGroups(), 0u);
}
