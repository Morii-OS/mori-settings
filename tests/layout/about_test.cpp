// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <gtest/gtest.h>

#include <fstream>
#include <sstream>
#include <string>

#include "pagetest.h"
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

// The About page is where a person goes to find out what they are running, so the mark at
// the top of it has to be Mori's, and it has to be the one mark the project drew rather than
// a second version of it invented here.
TEST(AboutPage, CarriesTheMoriBloom)
{
    PageFixture page("about");
    Window& window = page.window->window();
    auto* brand = findView<Picture>(window.contentView(), "about:brand");
    ASSERT_NE(brand, nullptr);
    EXPECT_TRUE(brand->path().ends_with("/images/mori-bloom.svg")) << brand->path();

    // The file the page points at is the identity master, unchanged: the canvas the bloom is
    // drawn on and the gradient id the artwork carries, not a redrawn flower.
    const std::string asset = read(std::string(SETTINGS_SOURCE_DIR) + "/images/mori-bloom.svg");
    ASSERT_FALSE(asset.empty());
    EXPECT_NE(asset.find("viewBox=\"0 0 512 512\""), std::string::npos);
    EXPECT_NE(asset.find("id=\"bloom\""), std::string::npos);
    EXPECT_NE(asset.find("#2F5B58"), std::string::npos);
    EXPECT_NE(asset.find("#9FB79A"), std::string::npos);

    // The mark is square, and full colour, so it gets its own space rather than being
    // stretched into a banner the way the logo it replaced was.
    const RectF rect = windowRect(window, "about:brand");
    EXPECT_EQ(rect.width, 96);
    EXPECT_EQ(rect.height, 96);
    // Above the page's own minimum for a full-colour mark.
    EXPECT_GE(rect.width, 48);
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
