#include "app/PdfUpdate.h"

#include <cstdio>
#include <locale>
#include <sstream>

namespace
{
/// @brief Reads the number behind a word.
/// @param text  The text to search.
/// @param word  The word; its last occurrence counts.
/// @return The digits; empty if there are none.
std::string numberAfter(const std::string& text, const std::string& word)
{
    const std::size_t found = text.rfind(word);
    if (found == std::string::npos)
        return {};
    const std::size_t start = found + word.size();
    const std::size_t end = text.find_first_not_of("0123456789", start);
    return text.substr(start, end == std::string::npos ? end : end - start);
}

/// @brief Finds the line of a dictionary with a certain entry.
/// @param dictionary The dictionary, with one entry per line.
/// @param key        The name of the entry with its slash.
/// @return Start and length of the line without its end; nothing if it is not there.
std::optional<std::pair<std::size_t, std::size_t>> findEntry(const std::string& dictionary,
                                                             const std::string& key)
{
    const std::size_t found = dictionary.find("\n" + key + " ");
    if (found == std::string::npos)
        return std::nullopt;
    const std::size_t end = dictionary.find('\n', found + 1);
    if (end == std::string::npos)
        return std::nullopt;
    return std::pair{found + 1, end - found - 1};
}
} // namespace

PdfUpdate::PdfUpdate(std::string document) : m_document(std::move(document))
{
    const std::size_t start = m_document.rfind("trailer\n");
    if (start == std::string::npos)
        return;
    const std::string trailer = m_document.substr(start);
    m_info = numberAfter(trailer, "/Info ");
    m_root = numberAfter(trailer, "/Root ");
    m_size = numberAfter(trailer, "/Size ");
    m_xref = numberAfter(trailer, "startxref\n");
}

std::optional<std::string> PdfUpdate::object(const std::string& number) const
{
    const std::string head = "\n" + number + " 0 obj\n";
    const std::size_t found = m_document.rfind(head);
    if (number.empty() || found == std::string::npos)
        return std::nullopt;
    const std::size_t start = found + head.size();
    const std::size_t end = m_document.find("endobj", start);
    if (end == std::string::npos)
        return std::nullopt;
    return m_document.substr(start, end - start);
}

void PdfUpdate::setProperties(const std::string& title, const std::string& author)
{
    const auto old = object(m_info);
    if (!old)
        return;
    std::string changed = "<<\n/Title " + title + "\n/Author " + author + "\n/Creator (Rastralo)\n";
    for (const char* key : {"/CreationDate", "/ModDate", "/Producer"})
    {
        if (const auto line = findEntry(*old, key))
            changed += old->substr(line->first, line->second) + "\n";
    }
    m_changes.emplace_back(m_info, changed + ">>\n");
}

bool PdfUpdate::cropPages(double width, double height)
{
    const std::string mark = "\n/Type /Page\n";
    bool isFound = false;
    for (std::size_t at = m_document.find(mark); at != std::string::npos;
         at = m_document.find(mark, at + 1))
    {
        // The number stands at the start of the line before the dictionary.
        const std::size_t head = m_document.rfind(" 0 obj\n", at);
        if (head == std::string::npos)
            return false;
        const std::size_t line = m_document.rfind('\n', head) + 1;
        const std::string number = m_document.substr(line, head - line);
        auto page = object(number);
        const auto box = page ? findEntry(*page, "/MediaBox") : std::nullopt;
        if (!box)
            return false;

        double left = 0;
        double bottom = 0;
        double right = 0;
        double top = 0;
        std::istringstream sizes(page->substr(box->first, box->second));
        sizes.imbue(std::locale::classic());
        std::string key;
        char bracket = 0;
        if (!(sizes >> key >> bracket >> left >> bottom >> right >> top))
            return false;

        std::ostringstream area;
        area.imbue(std::locale::classic());
        area << std::fixed << " [ " << (left + right - width) / 2 << ' '
             << (bottom + top - height) / 2 << ' ' << (left + right + width) / 2 << ' '
             << (bottom + top + height) / 2 << " ]";
        for (const char* name : {"/MediaBox", "/CropBox"})
        {
            if (const auto entry = findEntry(*page, name))
                page->replace(entry->first, entry->second, name + area.str());
        }
        m_changes.emplace_back(number, *page);
        isFound = true;
    }
    return isFound;
}

std::string PdfUpdate::finish() const
{
    if (m_changes.empty() || m_root.empty() || m_size.empty() || m_xref.empty())
        return m_document;
    std::string result = m_document;
    std::string table = "xref\n";
    for (const auto& [number, content] : m_changes)
    {
        char position[32] = "";
        std::snprintf(position, sizeof(position), "%010zu 00000 n\r\n", result.size());
        table += number + " 1\n" + position;
        result += number + " 0 obj\n" + content + "endobj\n";
    }
    const std::string start = std::to_string(result.size());
    result += table + "trailer\n<<\n";
    if (!m_info.empty())
        result += "/Info " + m_info + " 0 R\n";
    result += "/Prev " + m_xref + "\n/Root " + m_root + " 0 R\n/Size " + m_size
              + "\n>>\nstartxref\n" + start + "\n%%EOF\n";
    return result;
}

std::string PdfUpdate::textString(const std::string& utf16)
{
    constexpr char kDigits[] = "0123456789ABCDEF";
    std::string result = "<FEFF"; // the mark for this encoding
    for (const char c : utf16)
    {
        const auto byte = static_cast<unsigned char>(c);
        result += kDigits[byte / 16];
        result += kDigits[byte % 16];
    }
    return result + ">";
}
