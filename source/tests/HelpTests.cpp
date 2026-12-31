/// @file
/// @brief Checks that the pages of the user help fit together.

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <regex>
#include <set>
#include <string>
#include <vector>

namespace
{
/// @brief Reads a file of the help.
/// @param name Name of the file.
/// @return Its content; empty if it cannot be read.
std::string read(const std::string& name)
{
    std::ifstream file(std::filesystem::u8path(HELP_FOLDER) / name, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

/// @brief Finds all places in a text that match a pattern.
/// @param text    The text.
/// @param pattern A regular expression with one group.
/// @return What the group matched at each place.
std::vector<std::string> findAll(const std::string& text, const char* pattern)
{
    const std::regex regex(pattern);
    std::vector<std::string> found;
    for (std::sregex_iterator it(text.begin(), text.end(), regex), end; it != end; ++it)
        found.push_back((*it)[1].str());
    return found;
}

/// @brief Reads all pages.
/// @return Their names, and the places in them that links can lead to.
std::map<std::string, std::set<std::string>> anchorsOfPages()
{
    std::map<std::string, std::set<std::string>> pages;
    for (const auto& entry :
         std::filesystem::directory_iterator(std::filesystem::u8path(HELP_FOLDER)))
    {
        const std::string name = entry.path().filename().string();
        if (entry.path().extension() != ".html")
            continue;
        const std::vector<std::string> anchors = findAll(read(name), "<a name=\"([^\"]*)\"");
        pages[name] = {anchors.begin(), anchors.end()};
        EXPECT_EQ(pages[name].size(), anchors.size()) << name << " uses a name twice";
    }
    return pages;
}

/// @brief Checks that links lead somewhere.
/// @param links The links, such as "notes.html#triplets".
/// @param from  The file that has them.
void expectTargets(const std::vector<std::string>& links, const std::string& from)
{
    const auto pages = anchorsOfPages();
    for (const std::string& link : links)
    {
        const std::size_t hash = link.find('#');
        const std::string page = hash == 0 ? from : link.substr(0, hash);
        const auto found = pages.find(page);
        ASSERT_NE(found, pages.end()) << link << " in " << from;
        if (hash != std::string::npos) {
            EXPECT_EQ(found->second.count(link.substr(hash + 1)), 1U) << link << " in " << from;
        }
    }
}

constexpr const char* kLocal = "name=\"Local\" value=\"([^\"]*)\""; ///< Links of lists.
} // namespace

TEST(HelpTest, LinksBetweenPages)
{
    for (const auto& page : anchorsOfPages())
        expectTargets(findAll(read(page.first), "href=\"([^\"]*)\""), page.first);
}

TEST(HelpTest, ContentsHaveAllPages)
{
    const std::vector<std::string> links = findAll(read("rastralo.hhc"), kLocal);
    expectTargets(links, "rastralo.hhc");
    for (const auto& page : anchorsOfPages())
        EXPECT_EQ(std::count(links.begin(), links.end(), page.first), 1) << page.first;
}

TEST(HelpTest, Index)
{
    const std::vector<std::string> links = findAll(read("rastralo.hhk"), kLocal);
    EXPECT_FALSE(links.empty());
    expectTargets(links, "rastralo.hhk");
}
