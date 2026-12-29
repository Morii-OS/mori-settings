// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <gtest/gtest.h>

#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

// A branding gate over the whole application rather than over one page. The names that stay
// upstream's are technical - org.cutefish services, cutefish_* libraries, package and desktop
// identifiers, configuration paths - and renaming those is a release with a compatibility
// window. What a person reads is not technical, and a string they read that introduces this
// software as the project it derives from says the About page and every help screen are lying.
TEST(Branding, NoTranslatableStringNamesTheUpstreamProject)
{
    const std::filesystem::path root(SETTINGS_SOURCE_DIR);
    ASSERT_TRUE(std::filesystem::is_directory(root)) << root.string();

    // The text inside a tr() or trNoop() call, which is what reaches a user once a catalogue
    // is loaded.
    const std::vector<std::string> markers {"tr(", "trNoop("};
    const auto startsCall = [&](const std::string& text, size_t at) {
        if (at == 0)
            return true;
        const char before = text[at - 1];
        return !std::isalnum(static_cast<unsigned char>(before)) && before != '_';
    };

    std::vector<std::string> offenders;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
        if (!entry.is_regular_file())
            continue;
        const std::string extension = entry.path().extension().string();
        if (extension != ".cpp" && extension != ".h")
            continue;
        std::ifstream file(entry.path());
        std::stringstream stream;
        stream << file.rdbuf();
        const std::string text = stream.str();
        for (const std::string& marker : markers) {
            for (size_t at = text.find(marker); at != std::string::npos; at = text.find(marker, at + 1)) {
                if (!startsCall(text, at))
                    continue;
                // To the call's own closing parenthesis: a literal may span lines, and the
                // argument may be built from several of them.
                size_t depth = 0, end = at + marker.size() - 1;
                for (; end < text.size() && end - at < 4000; ++end) {
                    if (text[end] == '(')
                        ++depth;
                    else if (text[end] == ')' && --depth == 0)
                        break;
                }
                const std::string call = text.substr(at, end - at);
                if (call.find("Cutefish") != std::string::npos)
                    offenders.push_back(entry.path().string() + ": " + call.substr(0, 90));
            }
        }
    }
    for (const std::string& offender : offenders)
        std::cout << "user-visible string names the upstream project: " << offender << '\n';
    EXPECT_TRUE(offenders.empty());
}
