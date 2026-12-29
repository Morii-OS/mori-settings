// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <unistd.h>

#include "pagetest.h"
#include "ui/theme.h"
#include "widgets/picture.h"

using namespace cutefish::ui;
using settings::Picture;
using settings::testing::findView;
using settings::testing::windowRect;

namespace {

std::string read(const std::string& path)
{
    std::ifstream file(path);
    std::stringstream stream;
    stream << file.rdbuf();
    return stream.str();
}

} // namespace

// The brand resolver reads $MORI_BRAND_DIR first, so a test can stand up the master
// names without installing anything. Only the names matter here: what the masters are
// made of is mori-toolkit's tests' business.
class ScopedBrandDirectory
{
public:
    ScopedBrandDirectory()
    {
        char tmpl[] = "/tmp/mori-settings-brand-XXXXXX";
        const char* dir = ::mkdtemp(tmpl);
        EXPECT_NE(dir, nullptr);
        m_dir = dir;
        if (const char* saved = ::getenv("MORI_BRAND_DIR"))
            m_previous = saved;
        for (const char* stem : {"mori-bloom", "mori-bloom-symbolic", "mori-bloom-micro"}) {
            for (const char* ink : {"-dark", "-light", ""}) {
                const std::string name = m_dir + '/' + stem + ink + ".svg";
                std::ofstream out(name);
                out << "<svg/>";
                m_files.push_back(name);
            }
        }
        ::setenv("MORI_BRAND_DIR", m_dir.c_str(), 1);
    }

    ~ScopedBrandDirectory()
    {
        for (const std::string& file : m_files)
            ::remove(file.c_str());
        ::rmdir(m_dir.c_str());
        if (m_previous.empty())
            ::unsetenv("MORI_BRAND_DIR");
        else
            ::setenv("MORI_BRAND_DIR", m_previous.c_str(), 1);
    }

    const std::string& dir() const { return m_dir; }

private:
    std::string m_dir;
    std::string m_previous;
    std::vector<std::string> m_files;
};

// The About page is where a person goes to find out what they are running, so the mark
// at the top of it has to be Mori's, and it has to be the one mark the project drew. It
// used to be a copy of the bloom redrawn here in three sage tones, which was a second
// identity waiting to drift; it now comes from the same resolver the menu bar, the login
// screen and the boot splash ask.
TEST(AboutPage, CarriesTheMoriBloom)
{
    ScopedBrandDirectory brand;
    PageFixture page("about");
    Window& window = page.window->window();
    auto* logo = findView<Picture>(window.contentView(), "about:brand");
    ASSERT_NE(logo, nullptr);

    // The tone master, in the ink the current theme's ground needs.
    EXPECT_EQ(brand.dir() + (Theme::current().darkMode ? "/mori-bloom-dark.svg"
                                                       : "/mori-bloom-light.svg"),
              logo->path());

    // Square, at the size the page asks for, and not stretched into a banner the way the
    // logo it replaced was.
    const RectF rect = windowRect(window, "about:brand");
    EXPECT_EQ(rect.width, 96);
    EXPECT_EQ(rect.height, 96);
    // Above the 48 px floor the fold measured off the reference stops reading.
    EXPECT_GE(rect.width, 48);
}

// What the page used to show, and what must not come back: neither the eye logo of the
// desktop Mori derives from nor a settings-local copy of Mori's own mark is one of the
// pictures this application installs. One identity, installed once, by mori-toolkit.
TEST(AboutPage, InstallsNoBrandImageOfItsOwn)
{
    EXPECT_TRUE(read(std::string(SETTINGS_SOURCE_DIR) + "/images/logo.svg").empty());
    EXPECT_TRUE(read(std::string(SETTINGS_SOURCE_DIR) + "/images/mori-bloom.svg").empty());
}

// What the page used to show, and what must not come back: the eye logo of the desktop Mori
// derives from is no longer one of the pictures this application installs.
TEST(AboutPage, InstallsNoLogoOfTheDesktopItDerivesFrom)
{
    EXPECT_TRUE(read(std::string(SETTINGS_SOURCE_DIR) + "/images/logo.svg").empty());
}

// Centred on the page and on top of it, at a narrow window as at a wide one.
TEST(AboutPage, SitsCentredAboveTheRowsAtEveryWidth)
{
    PageFixture page("about");
    Window& window = page.window->window();
    for (const int width : {640, 900, 1440}) {
        window.resize({double(width), 820});
        window.grab();
        const RectF brand = windowRect(window, "about:brand");
        const RectF body = windowRect(window, "page:about");
        const RectF wordmark = windowRect(window, "about:product");
        ASSERT_GT(brand.width, 0) << width;
        ASSERT_GT(body.width, 0) << width;
        ASSERT_GT(wordmark.width, 0) << width;
        // Two chained centring steps meet here: the brand column on the page, and the mark
        // inside a column as wide as the wordmark's text advance. Each is rounded onto the
        // device grid, so at 150% they can leave a device pixel between the mark's axis and
        // the page's. A mark that was merely pushed to one side sits off by tens of them.
        EXPECT_NEAR(brand.x + brand.width / 2, body.x + body.width / 2, 2.0) << width;
        // The mark and the name it stands under are on one axis.
        EXPECT_NEAR(brand.x + brand.width / 2, wordmark.x + wordmark.width / 2, 2.0) << width;
        // The mark leads the page: nothing of the page's own is above it but the header.
        EXPECT_GT(brand.y, 0) << width;
        // The rows come under it, clear of the mark's own space.
        const RectF name = windowRect(window, "about:name");
        EXPECT_GT(name.y, brand.y + brand.height) << width;
    }
}
