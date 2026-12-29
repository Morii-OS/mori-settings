// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>

#include "pagetest.h"
#include "ui/layout.h"
#include "ui/switch.h"
#include "ui/text_field.h"
#include "ui/window.h"
#include "widgets/card.h"
#include "widgets/listrow.h"
#include "widgets/metrics.h"
#include "window/pagelist.h"
#include "window/pagetints.h"
#include "window/settingswindow.h"

using namespace cutefish::ui;
using namespace settings;
using settings::testing::isHidden;
using settings::testing::windowRect;

TEST(Foundation, SidebarLinesUpWithTheMetrics)
{
    SettingsWindow settingsWindow;
    Window& window = settingsWindow.window();
    window.setScale(1.5);
    window.resize({900, 610});
    settingsWindow.reveal();
    window.grab();
    const RectF search = windowRect(window, "sidebar:search");
    EXPECT_EQ(search.x, 12);
    EXPECT_EQ(search.y, 48);
    EXPECT_EQ(search.width, 192);
    EXPECT_EQ(search.height, 28);
    // Wi-Fi opens first; its entry is 34 high and inset by the sidebar margin.
    const RectF wifi = windowRect(window, "sidebar:wlan");
    EXPECT_EQ(wifi.x, 12);
    EXPECT_EQ(wifi.width, 192);
    EXPECT_EQ(wifi.height, 34);
    const RectF page = windowRect(window, "page:wlan");
    EXPECT_EQ(page.x, 216);
    EXPECT_EQ(page.width, 684);
}

TEST(ListRow, KeepsTheRowHeights)
{
    Window window;
    window.setScale(1.5);
    window.resize({400, 300});
    // At its own height, as a page column holds it.
    auto page = std::make_unique<Column>();
    Card* card = page->addChild<Card>(Card::Style::List);
    ListRow* plain = card->addChild<ListRow>("Plain");
    plain->setName("plain");
    InfoRow* empty = card->addChild<InfoRow>("Empty", "");
    empty->setName("empty");
    InfoRow* info = card->addChild<InfoRow>("Info", "Value");
    info->setName("info");
    SwitchRow* toggle = card->addChild<SwitchRow>("Toggle");
    toggle->setName("toggle");
    ComboRow* combo = card->addChild<ComboRow>("Choice");
    combo->setName("combo");
    TextFieldRow* field = card->addChild<TextFieldRow>("Field", 120);
    field->setName("field");
    window.setContentView(std::move(page));
    window.show();
    for (double scale : {1.0, 1.75, 2.0}) {
        SCOPED_TRACE(scale);
        window.setScale(scale);
        window.grab();
        for (const char* name : {"plain", "info", "toggle", "combo", "field"})
            EXPECT_NEAR(windowRect(window, name).height, 40, 0.5 / scale) << name;
        EXPECT_TRUE(isHidden(window, "empty"));
        EXPECT_NEAR(windowRect(window, "info").y, 40, 0.5 / scale);
        for (const View* control : {static_cast<View*>(toggle->control()), static_cast<View*>(field->field())}) {
            const RectF bounds = control->geometry();
            EXPECT_NEAR(bounds.y + bounds.height / 2, 20, 1 / scale);
        }
    }
}

// The sidebar's pane tints are a set held in one file, not a number each page brought with it.
// The list had accumulated sixteen literals, six of them blues no screen tells apart and the
// same grey written twice; every entry now takes one of twelve, and taking one is checked here
// rather than remembered by whoever adds the next page.
TEST(Foundation, PaneTintsComeFromTheSet)
{
    for (const PageInfo& page : pages()) {
        EXPECT_TRUE(std::find(tint::all.begin(), tint::all.end(), page.iconColor) != tint::all.end())
                << page.id << " has a tint of its own";
    }
    // A set with two members a screen cannot separate is a set with a mistake in it.
    for (size_t i = 0; i < tint::all.size(); ++i) {
        for (size_t j = i + 1; j < tint::all.size(); ++j) {
            EXPECT_NE(tint::all[i], tint::all[j]) << i << ' ' << j;
        }
    }
}

// The sidebar's sections are what makes twenty-odd tiles findable. Each one is
// named, each runs once and in the order its pages sit, and a sub page belongs to
// the sidebar page it opens from rather than to a section of its own - a group
// that came back after another one would be headed twice, and a name no page uses
// is a claim about the app that is not true.
TEST(Foundation, SidebarSectionsAreNamedAndRunOnce)
{
    const std::vector<const char*>& titles = groupTitles();
    ASSERT_EQ(5u, titles.size());
    for (const char* title : titles) {
        ASSERT_NE(title, nullptr);
        EXPECT_FALSE(std::string(title).empty());
    }

    std::vector<int> counts(titles.size(), 0);
    int shown = 0;
    for (const PageInfo& page : pages()) {
        if (page.group == 0) {
            EXPECT_FALSE(page.parentId.empty()) << page.id;
            continue;
        }
        EXPECT_TRUE(page.parentId.empty()) << page.id;
        ASSERT_GE(page.group, 1) << page.id;
        ASSERT_LE(page.group, int(titles.size())) << page.id;
        ++counts[size_t(page.group - 1)];
        EXPECT_GE(page.group, shown) << page.id;
        shown = page.group;
    }
    for (size_t i = 0; i < counts.size(); ++i)
        EXPECT_GT(counts[i], 0) << "section " << i + 1;
}

// The number a page carries is the section whose name goes above it, and nothing is
// named for a number no page uses.
TEST(Foundation, GroupTitleAnswersForTheSectionsOnly)
{
    const std::vector<const char*>& titles = groupTitles();
    ASSERT_FALSE(titles.empty());
    EXPECT_STREQ(titles.front(), groupTitle(1).c_str());
    EXPECT_STREQ(titles.back(), groupTitle(int(titles.size())).c_str());
    EXPECT_TRUE(groupTitle(0).empty());
    EXPECT_TRUE(groupTitle(int(titles.size()) + 1).empty());
}

// Every tile the sidebar and the pages lead with is drawn from the app's own set.
// The toolkit's glyphs are a different weight and a different corner, so a column
// that mixes the two reads as two columns, and an entry whose file is missing shows
// nothing but a coloured square.
TEST(Foundation, PageIconsComeFromTheSidebarSet)
{
    for (const PageInfo& page : pages()) {
        EXPECT_TRUE(page.icon.ends_with(".svg")) << page.id << " takes a toolkit glyph";
        const std::string file = std::string(SETTINGS_SOURCE_DIR) + "/images/sidebar/dark/" + page.icon;
        std::error_code error;
        EXPECT_TRUE(std::filesystem::exists(file, error)) << page.id << " -> " << file;
        // Every glyph in the set scales itself to the tile it is drawn into; a file
        // without a viewBox would be pasted at its own pixel size instead.
        if (!error) {
            std::ifstream stream(file);
            const std::string contents{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
            EXPECT_NE(contents.find("viewBox"), std::string::npos) << page.icon;
        }
    }
}

// On screen: a name above each run of entries, inset like the entries it stands
// over, under the search field and under the section before it.
TEST(Foundation, SidebarNamesTheSectionItIsShowing)
{
    SettingsWindow settingsWindow;
    Window& window = settingsWindow.window();
    window.setScale(1.5);
    window.resize({900, 610});
    settingsWindow.reveal();
    window.grab();

    const RectF search = windowRect(window, "sidebar:search");
    ASSERT_GT(search.width, 0);
    double above = search.y + search.height;
    for (size_t index = 0; index < groupTitles().size(); ++index) {
        const int group = int(index) + 1;
        const std::string name = "sidebar:group-" + std::to_string(group);
        const RectF header = windowRect(window, name);
        ASSERT_GT(header.width, 0) << name << " is not drawn";
        ASSERT_GT(header.height, 0) << name;
        EXPECT_EQ(header.x, search.x) << name;
        EXPECT_EQ(header.width, search.width) << name;
        EXPECT_GT(header.y, above) << name;
        above = header.y + header.height;

        // The first entry the section is showing, which is the one its name stands over.
        const PageInfo* first = nullptr;
        for (const PageInfo& page : pages()) {
            if (page.group != group || !page.parentId.empty())
                continue;
            if (windowRect(window, "sidebar:" + page.id).width > 0) {
                first = &page;
                break;
            }
        }
        ASSERT_NE(first, nullptr) << "section " << group << " shows no entry";
        const RectF entry = windowRect(window, "sidebar:" + first->id);
        EXPECT_GT(entry.y, header.y + header.height) << first->id;
        // Not a whole row's gap either: the name is the separation, and the entry
        // follows it the way one entry follows another.
        EXPECT_LT(entry.y - header.y - header.height, metrics::sidebarItemHeight) << first->id;
    }
}
