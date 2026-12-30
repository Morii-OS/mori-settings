// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "base/dbus.h"
#include "base/event_loop.h"
#include "base/timer.h"
#include "pages/softwareupdate/softwareupdate.h"
#include "softwareupdate_fake.h"
#include "ui/application.h"
#include "ui/header_button.h"
#include "ui/label.h"
#include "ui/progress_bar.h"
#include "ui/window.h"
#include "widgets/listrow.h"
#include "widgets/metrics.h"
#include "widgets/sections.h"
#include "window/page.h"
#include "window/settingswindow.h"

using namespace cutefish;
using namespace cutefish::ui;
using namespace settings;
using namespace std::chrono_literals;
using settings::testing::FakeService;

namespace {

bool waitFor(const std::function<bool()>& condition, std::chrono::milliseconds timeout = 5s)
{
    base::EventLoop& loop = Application::instance()->loop();
    if (condition())
        return true;
    base::Timer poll(&loop);
    poll.onTimeout = [&] {
        if (condition())
            loop.quit();
    };
    base::Timer limit(&loop);
    limit.setSingleShot(true);
    limit.onTimeout = [&loop] { loop.quit(); };
    poll.start(5ms);
    limit.start(timeout);
    loop.run();
    return condition();
}

View* findView(View* view, const std::string& name)
{
    if (!view)
        return nullptr;
    if (view->name() == name)
        return view;
    for (const auto& child : view->children()) {
        if (View* found = findView(child.get(), name))
            return found;
    }
    return nullptr;
}

bool isShown(View* view)
{
    for (; view; view = view->parent()) {
        if (!view->isVisible())
            return false;
    }
    return true;
}

template<typename T>
std::vector<T*> findAll(View* view)
{
    std::vector<T*> found;
    if (auto* match = dynamic_cast<T*>(view))
        found.push_back(match);
    for (const auto& child : view->children()) {
        for (T* match : findAll<T>(child.get()))
            found.push_back(match);
    }
    return found;
}

struct SoftwareUpdatePageTest : ::testing::Test
{
    void SetUp() override
    {
        SoftwareUpdate::setBus(base::dbus::Connection::session());
        service = std::make_unique<FakeService>();
    }

    void TearDown() override
    {
        settingsWindow.reset();
        service.reset();
        SoftwareUpdate::setBus(nullptr);
    }

    void openWindow()
    {
        settingsWindow = std::make_unique<SettingsWindow>();
        window().setScale(1.5);
        window().resize({900, 820});
        settingsWindow->reveal();
        window().grab();
    }

    bool openPage()
    {
        openWindow();
        settingsWindow->switchToPage("softwareupdate");
        window().grab();
        return settingsWindow->currentPage() && settingsWindow->currentPage()->title() == "Software Update";
    }

    Window& window() { return settingsWindow->window(); }
    View* view(const std::string& name) { return findView(settingsWindow->currentPage(), name); }
    std::string text(const std::string& name)
    {
        auto* label = dynamic_cast<Label*>(view(name));
        return label && isShown(label) ? label->text() : std::string();
    }
    RectF rect(const std::string& name)
    {
        View* v = view(name);
        if (!v)
            return {-1, -1, -1, -1};
        const PointF origin = v->mapToWindow({0, 0});
        return {origin.x, origin.y, v->geometry().width, v->geometry().height};
    }
    // An InfoRow's two labels: what it is called, then what it says.
    std::vector<Label*> info(const std::string& name)
    {
        std::vector<Label*> labels = findAll<Label>(view(name));
        return labels;
    }
    // Lets the change reach the page, and lays it out again.
    bool shows(const std::string& title)
    {
        return waitFor([&] {
            window().grab();
            return text("softwareupdate:title") == title;
        });
    }

    std::unique_ptr<FakeService> service;
    std::unique_ptr<SettingsWindow> settingsWindow;
};

} // namespace

TEST_F(SoftwareUpdatePageTest, TheButtonsCentreOnTheirLines)
{
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(shows("2 updates available"));
    // The check button follows the list title's text, centred on its line.
    auto* check = view("softwareupdate:check");
    ASSERT_TRUE(check);
    const auto labels = findAll<SectionLabel>(view("softwareupdate:list"));
    ASSERT_FALSE(labels.empty());
    Label* title = labels.front()->label();
    const PointF titleOrigin = title->mapToWindow({0, 0});
    const PointF checkOrigin = check->mapToWindow({0, 0});
    EXPECT_NEAR(titleOrigin.y + title->geometry().height / 2, checkOrigin.y + check->geometry().height / 2, 0.5);
    EXPECT_GT(checkOrigin.x, titleOrigin.x + title->geometry().width);

    service->state = "updating";
    service->progress = 42;
    service->canCancel = true;
    service->change();
    ASSERT_TRUE(shows("Downloading updates… 42%"));
    auto* bar = dynamic_cast<ProgressBar*>(view("softwareupdate:progress"));
    auto* stop = dynamic_cast<HeaderButton*>(view("softwareupdate:stop"));
    ASSERT_TRUE(bar && stop);
    // The stop button ends the bar's line, centred on the bar.
    const RectF barRect = {bar->mapToWindow({0, 0}).x, bar->mapToWindow({0, 0}).y, bar->geometry().width,
                           bar->geometry().height};
    const PointF stopOrigin = stop->mapToWindow({0, 0});
    EXPECT_NEAR(barRect.y + barRect.height / 2, stopOrigin.y + stop->geometry().height / 2, 0.5);
    EXPECT_GT(stopOrigin.x, barRect.x + barRect.width);

    // Without the stop button the bar keeps its length.
    service->phase = "installing";
    service->progress = 80;
    service->canCancel = false;
    service->change();
    ASSERT_TRUE(shows("Installing updates… 80%"));
    EXPECT_DOUBLE_EQ(bar->mapToWindow({0, 0}).x, barRect.x);
    EXPECT_DOUBLE_EQ(bar->geometry().width, barRect.width);
}

// What the offer was checked against is a list of read-only lines: the name at
// the start, the value ending the line, none of them overlapping the next.
TEST_F(SoftwareUpdatePageTest, TheArchiveLinesEndWhereThePageDoes)
{
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(shows("2 updates available"));
    ASSERT_TRUE(waitFor([&] {
        window().grab();
        return isShown(view("softwareupdate:archive:index"));
    }));

    const RectF page = rect("page:softwareupdate");
    ASSERT_GT(page.width, 0);
    RectF previous;
    for (const char* name : {"softwareupdate:archive:system",
                             "softwareupdate:archive:version",
                             "softwareupdate:archive:updater",
                             "softwareupdate:archive:address",
                             "softwareupdate:archive:suite",
                             "softwareupdate:archive:architecture",
                             "softwareupdate:archive:key",
                             "softwareupdate:archive:expires",
                             "softwareupdate:archive:checked",
                             "softwareupdate:archive:index"}) {
        SCOPED_TRACE(name);
        const RectF row = rect(name);
        ASSERT_GT(row.width, 0) << name;
        // Stacked, not overlapping, and inside the page's column.
        EXPECT_GE(row.y, previous.y + previous.height - 0.5);
        EXPECT_LE(row.x + row.width, page.x + page.width + 0.5);
        previous = row;

        const std::vector<Label*> labels = info(name);
        ASSERT_EQ(labels.size(), 2u) << name;
        const RectF title = {labels.front()->mapToWindow({0, 0}).x, labels.front()->mapToWindow({0, 0}).y,
                             labels.front()->geometry().width, labels.front()->geometry().height};
        const RectF value = {labels.back()->mapToWindow({0, 0}).x, labels.back()->mapToWindow({0, 0}).y,
                             labels.back()->geometry().width, labels.back()->geometry().height};
        // The name starts the line and the value ends it, at the card's padding.
        EXPECT_NEAR(title.x, row.x + metrics::cardHorizontalPadding, 0.5) << name;
        EXPECT_NEAR(value.x + value.width, row.x + row.width - metrics::cardHorizontalPadding, 0.5) << name;
        // A value as long as an address or a fingerprint takes its share of the
        // line rather than squeezing the name beside it out.
        EXPECT_LE(value.width, std::ceil(row.width * 0.65) + 0.5) << name;
        EXPECT_GE(value.x, title.x) << name;
    }
}

// The recovery line is the updater's own words over several lines, so the row
// takes the height its text needs instead of cutting it at one line.
TEST_F(SoftwareUpdatePageTest, TheRecoveryTextKeepsItsLines)
{
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(shows("2 updates available"));
    ASSERT_TRUE(waitFor([&] {
        window().grab();
        return isShown(view("softwareupdate:recovery:text"));
    }));
    const std::vector<Label*> bodies = findAll<Label>(view("softwareupdate:recovery:text"));
    // The row's own (empty, hidden) label and the body.
    ASSERT_EQ(bodies.size(), 2u);
    Label* body = nullptr;
    for (Label* label : bodies) {
        if (isShown(label) && !label->text().empty())
            body = label;
    }
    ASSERT_TRUE(body);
    // All of it, unwrapped by nothing: the row takes the height the text needs.
    EXPECT_EQ(body->text(), service->recovery);

    // Nothing to disclose, nothing shown.
    service->recovery.clear();
    service->change();
    ASSERT_TRUE(waitFor([&] {
        window().grab();
        return !isShown(view("softwareupdate:recovery"));
    }));
}

// The release section is read-only lines like the archive's, stacked in order inside the
// page's column, with its one button ending where the card's text does. An index that named
// no release takes the section away rather than leaving a card of blank lines.
TEST_F(SoftwareUpdatePageTest, TheReleaseLinesStayInsideThePage)
{
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(shows("2 updates available"));
    ASSERT_TRUE(waitFor([&] {
        window().grab();
        return isShown(view("softwareupdate:release:available"));
    }));

    const RectF page = rect("page:softwareupdate");
    ASSERT_GT(page.width, 0);
    // The section is the column holding the lines, so it starts after the status card and
    // ends where its last line does; the lines themselves are what stack.
    const RectF status = rect("softwareupdate:status");
    const RectF section = rect("softwareupdate:release");
    ASSERT_GT(section.width, 0);
    EXPECT_GE(section.y, status.y + status.height - 0.5);
    EXPECT_LE(section.x + section.width, page.x + page.width + 0.5);
    RectF previous = status;
    for (const char* name : {"softwareupdate:release:name",
                             "softwareupdate:release:available",
                             "softwareupdate:release:channel",
                             "softwareupdate:release:released",
                             "softwareupdate:release:size",
                             "softwareupdate:release:notes",
                             "softwareupdate:release:notes-row"}) {
        SCOPED_TRACE(name);
        const RectF row = rect(name);
        ASSERT_GT(row.width, 0) << name;
        EXPECT_GE(row.y, previous.y + previous.height - 0.5) << name;
        EXPECT_LE(row.x + row.width, page.x + page.width + 0.5) << name;
        previous = row;
    }
    EXPECT_GE(section.y + section.height, previous.y + previous.height - 0.5);

    // The button is inside its row, ending at the card's padding like a value does.
    const RectF notes = rect("softwareupdate:release:notes-row");
    const RectF button = rect("softwareupdate:release:notes-button");
    ASSERT_GT(button.width, 0);
    EXPECT_GE(button.y, notes.y - 0.5);
    EXPECT_LE(button.y + button.height, notes.y + notes.height + 0.5);
    EXPECT_LE(button.x + button.width, notes.x + notes.width - metrics::cardHorizontalPadding + 0.5);
    EXPECT_GT(button.x + button.width, notes.x + notes.width - metrics::cardHorizontalPadding - 40);

    service->release.clear();
    service->change();
    ASSERT_TRUE(waitFor([&] {
        window().grab();
        return !isShown(view("softwareupdate:release"));
    }));
}

// The release's own description, at the widths the window is allowed to be. Prose is the part of
// this page that can outgrow a layout: a bullet the page could not wrap would run past the card,
// and a section that grew without limit would push the metadata lines and the notes link off the
// bottom of the page, where nobody scrolls to find out what they are installing.
// A refusal is the state where a person actually reads this page, so its rows have to survive a
// narrow window too, and the sentences are mori-update's own - a free-space refusal names three
// paths and four sizes - which is exactly the kind of text that pushes a layout sideways if it is
// not allowed to wrap.
TEST_F(SoftwareUpdatePageTest, TheRefusalFitsThePage)
{
    service->state = "blocked";
    service->channel = "stable";
    service->notes = {"this machine follows the stable channel (suite trixie-stable), and "
                      "https://cdn.morii-os.dev/mori-os publishes nightly. Nothing was offered.",
                      "there is not enough free space for this update (the 1.0 GiB download plus "
                      "the 1.0 GiB copy kept for rollback, on the filesystem holding "
                      "/var/cache/apt/archives: needs 1.1 GiB free, 40.0 MiB is free)."};
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(waitFor([&] {
        window().grab();
        return isShown(view("softwareupdate:blocked:reasons"));
    }));

    double tallest = 0;
    double shortest = 0;
    for (const int width : {640, 900, 1440}) {
        SCOPED_TRACE(width);
        window().resize({double(width), 820});
        window().grab();
        const RectF page = rect("page:softwareupdate");
        const RectF card = rect("softwareupdate:blocked:reasons");
        ASSERT_GT(card.width, 0);
        EXPECT_GE(card.x, page.x - 0.5);
        EXPECT_LE(card.x + card.width, page.x + page.width + 0.5);

        // Two reasons, two rows, one under the other - and each inside the card carrying them.
        std::vector<RectF> rows;
        for (View* child : findAll<View*>(settingsWindow->currentPage())) {
            if (child->name() != "softwareupdate:blocked:reason")
                continue;
            const PointF origin = child->mapToWindow({0, 0});
            const RectF bounds = {origin.x, origin.y, child->geometry().width,
                                  child->geometry().height};
            EXPECT_GT(bounds.width, 0);
            EXPECT_GE(bounds.x, card.x - 0.5);
            EXPECT_LE(bounds.x + bounds.width, card.x + card.width + 0.5);
            rows.push_back(bounds);
        }
        ASSERT_EQ(rows.size(), 2u);
        EXPECT_GE(rows[1].y, rows[0].y + rows[0].height - 0.5);

        // Wrapping, measured: the same two sentences take more height the narrower the window.
        const double height = rows[1].y + rows[1].height - rows[0].y;
        tallest = std::max(tallest, height);
        shortest = shortest == 0 ? height : std::min(shortest, height);
    }
    EXPECT_GT(tallest, shortest) << "the refusal rows did not wrap, they were cut";
}

TEST_F(SoftwareUpdatePageTest, TheReleaseProseHoldsAtEveryWidth)
{
    const std::string longLine = "A release note long enough that it cannot fit on one line at "
                                 "any width this window is allowed to be, which is the point.";
    std::string features;
    for (int n = 1; n <= 6; ++n) {
        if (n != 1)
            features += "\n";
        features += "Feature " + std::to_string(n) + ": " + longLine;
    }
    service->release["intro"] = longLine;
    service->release["features"] = features;
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(waitFor([&] {
        window().grab();
        return isShown(view("softwareupdate:release:features"));
    }));

    double tallest = 0;
    double shortest = 0;
    for (const int width : {640, 900, 1440}) {
        SCOPED_TRACE(width);
        window().resize({double(width), 820});
        window().grab();
        const RectF page = rect("page:softwareupdate");
        const RectF card = rect("softwareupdate:release:detail");
        const RectF body = rect("softwareupdate:release:features");
        ASSERT_GT(card.width, 0);
        ASSERT_GT(body.width, 0);
        // Inside the page, and the prose inside the card that carries it.
        EXPECT_GE(card.x, page.x - 0.5);
        EXPECT_LE(card.x + card.width, page.x + page.width + 0.5);
        EXPECT_GE(body.x, card.x - 0.5);
        EXPECT_LE(body.x + body.width, card.x + card.width + 0.5);

        // The order a person reads the section in: the release, what it says about itself, then
        // the metadata the archive also carried, then the link out to the full notes.
        const RectF name = rect("softwareupdate:release:name");
        const RectF intro = rect("softwareupdate:release:intro");
        const RectF available = rect("softwareupdate:release:available");
        const RectF size = rect("softwareupdate:release:size");
        const RectF notes = rect("softwareupdate:release:notes-row");
        EXPECT_GT(name.height, 0);
        EXPECT_GE(intro.y, name.y + name.height - 0.5);
        EXPECT_GE(body.y, intro.y + intro.height - 0.5);
        EXPECT_GE(available.y, card.y + card.height - 0.5);
        EXPECT_GE(size.y, available.y + available.height - 0.5);
        EXPECT_GE(notes.y, size.y + size.height - 0.5);

        // Wrapping, measured rather than asked for: the same text at a narrower width has to
        // occupy more height, which is what a label that ellipsised instead would fail.
        const double height = body.height;
        tallest = std::max(tallest, height);
        shortest = shortest == 0 ? height : std::min(shortest, height);
        EXPECT_GT(height, 0);
    }
    EXPECT_GT(tallest, shortest * 1.5) << "the release prose did not wrap, it just got cut";
}

// A heading with nothing under it is a claim the index did not make. Every section of the
// description hides itself when its list is empty, and the one sentence that says the archive
// described nothing takes their place, so a blank space is never read as "nothing to report".
TEST_F(SoftwareUpdatePageTest, NoReleaseHeadingStandsOverAnEmptyList)
{
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(waitFor([&] {
        window().grab();
        return isShown(view("softwareupdate:release:available"));
    }));
    for (const char* name : {"softwareupdate:release:features",
                             "softwareupdate:release:improvements",
                             "softwareupdate:release:fixes",
                             "softwareupdate:release:security"}) {
        SCOPED_TRACE(name);
        EXPECT_FALSE(isShown(view(name))) << "shown with nothing published for it";
    }
    EXPECT_TRUE(isShown(view("softwareupdate:release:silent")));
    // The fold controls go with their lists: a click that shows nothing is a broken control.
    EXPECT_FALSE(isShown(view("softwareupdate:release:features:more")));

    service->release["fixes"] = "One fix, and the heading earns its place.";
    service->change();
    ASSERT_TRUE(waitFor([&] {
        window().grab();
        return isShown(view("softwareupdate:release:fixes"));
    }));
    EXPECT_FALSE(isShown(view("softwareupdate:release:silent")));
    EXPECT_FALSE(isShown(view("softwareupdate:release:features")));
}
