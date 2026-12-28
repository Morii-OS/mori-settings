// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/application_registry.h"
#include "base/dbus.h"
#include "base/event_loop.h"
#include "pages/softwareupdate/softwareupdate.h"
#include "scenario.h"
#include "softwareupdate_fake.h"
#include "ui/application.h"
#include "ui/header_button.h"
#include "ui/icon.h"
#include "ui/progress_bar.h"
#include "widgets/listrow.h"

using namespace cutefish;
using namespace cutefish::ui;
using namespace settings;
using namespace std::chrono_literals;
using settings::testing::FakeService;
using settings::testing::PendingEntry;

namespace {

bool waitFor(const std::function<bool()>& condition, std::chrono::milliseconds timeout = 5s)
{
    return TestDriver::waitFor(condition, timeout);
}

bool contains(const std::vector<std::string>& texts, const std::string& wanted)
{
    return std::find(texts.begin(), texts.end(), wanted) != texts.end();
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
        scenario.reset();
        service.reset();
        SoftwareUpdate::setBus(nullptr);
    }

    TestDriver& driver() { return scenario->driver; }

    bool openPage()
    {
        scenario.emplace("general");
        if (!waitFor([&] { return inGeneral(); }))
            return false;
        driver().click("general:softwareupdate");
        return driver().shows("page:softwareupdate");
    }

    bool inGeneral() { return driver().shows("general:softwareupdate"); }
    std::string text(const std::string& name) { return driver().shows(name) ? driver().text(name) : std::string(); }
    std::vector<std::string> texts(const std::string& name) { return driver().texts(name); }
    size_t calls(const std::string& method) const
    {
        return size_t(std::count(service->calls.begin(), service->calls.end(), method));
    }
    // Lets the change reach the page, and lays it out again.
    bool showsTitle(const std::string& title)
    {
        return waitFor([&] {
            driver().layout();
            return text("softwareupdate:title") == title;
        });
    }
    // Waits for the service to answer, then for the answer to be on the page.
    bool asked(const std::string& method)
    {
        if (!waitFor([&] { return calls(method) == 1; }))
            return false;
        driver().layout();
        return true;
    }

    std::unique_ptr<FakeService> service;
    std::optional<Scenario> scenario;
};

} // namespace

// A machine that ships no updater shows no page, because there would be nothing
// for it to say.
TEST_F(SoftwareUpdatePageTest, WithoutTheUpdaterThereIsNoPage)
{
    service.reset();
    scenario.emplace("general");
    EXPECT_TRUE(waitFor([&] { return driver().shows("general:language") && !inGeneral(); }));
}

TEST_F(SoftwareUpdatePageTest, InstallsAndSuggestsARestart)
{
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(showsTitle("2 updates available"));
    EXPECT_EQ(text("softwareupdate:detail"),
              "4 MB to download. You can keep working while they install.");
    EXPECT_TRUE(driver().shows("softwareupdate:list"));
    EXPECT_FALSE(driver().shows("softwareupdate:progress"));
    EXPECT_TRUE(driver().shows("softwareupdate:action"));
    EXPECT_EQ(driver().text("softwareupdate:action"), "Update Now");
    // What each of the two costs, next to its versions.
    EXPECT_TRUE(contains(texts("softwareupdate:size:mori-desktop"), "1 MB"));
    EXPECT_TRUE(contains(texts("softwareupdate:size:mori-update"), "3 MB"));
    EXPECT_TRUE(driver().showsText("1.0.0 \u2192 1.0.1"));
    EXPECT_TRUE(driver().showsText("2 \u2192 3"));

    // The button beside the list's title checks again.
    EXPECT_TRUE(driver().shows("softwareupdate:check"));
    driver().click("softwareupdate:check");
    ASSERT_TRUE(waitFor([&] { return service->calls == std::vector<std::string>{"Check"}; }));
    service->calls.clear();
    driver().click("softwareupdate:action");
    ASSERT_TRUE(asked("Update"));

    service->state = "updating";
    service->progress = 42;
    service->canCancel = true;
    service->change();
    ASSERT_TRUE(showsTitle("Downloading updates… 42%"));
    const auto* bar = driver().find<ProgressBar>("softwareupdate:progress");
    const auto* stop = driver().find<HeaderButton>("softwareupdate:stop");
    ASSERT_TRUE(bar && stop);
    EXPECT_TRUE(driver().shows("softwareupdate:progress"));
    EXPECT_TRUE(driver().shows("softwareupdate:stop"));
    EXPECT_DOUBLE_EQ(bar->value(), 0.42);
    EXPECT_EQ(stop->toolTip(), "Stop");
    EXPECT_FALSE(driver().shows("softwareupdate:detail"));
    EXPECT_FALSE(driver().shows("softwareupdate:action"));
    EXPECT_TRUE(driver().shows("softwareupdate:list"));
    EXPECT_FALSE(driver().shows("softwareupdate:check"));
    driver().click("softwareupdate:stop");
    ASSERT_TRUE(waitFor([&] { return service->calls.back() == "Cancel"; }));

    // Installing can no longer be stopped.
    service->phase = "installing";
    service->progress = 80;
    service->canCancel = false;
    service->change();
    ASSERT_TRUE(showsTitle("Installing updates… 80%"));
    EXPECT_FALSE(driver().shows("softwareupdate:stop"));
    EXPECT_TRUE(driver().shows("softwareupdate:progress"));

    service->state = "restart";
    service->pending.clear();
    service->change();
    ASSERT_TRUE(showsTitle("Updates installed"));
    EXPECT_EQ(text("softwareupdate:detail"), "Restart the computer to finish installing them.");
    EXPECT_FALSE(driver().shows("softwareupdate:list"));
    EXPECT_EQ(driver().text("softwareupdate:action"), "Restart");

    // Nothing restarts before the confirmation, and not when it is turned down.
    driver().click("softwareupdate:action");
    auto confirmation = scenario->dialog();
    ASSERT_TRUE(confirmation);
    waitFor([] { return false; }, 100ms);
    EXPECT_EQ(calls("Restart"), 0u);
    confirmation->typeKey(key::Escape);
    confirmation.reset();
    EXPECT_TRUE(waitFor([&] { return driver().dialog() == nullptr; }));
    waitFor([] { return false; }, 100ms);
    EXPECT_EQ(calls("Restart"), 0u);

    driver().click("softwareupdate:action");
    confirmation = scenario->dialog();
    ASSERT_TRUE(confirmation);
    ASSERT_TRUE(confirmation->clickText("Restart"));
    ASSERT_TRUE(waitFor([&] { return calls("Restart") == 1; }));
    waitFor([] { return false; }, 100ms);
    EXPECT_EQ(calls("Restart"), 1u);
}

// The point of Mori's archive is that a person can check it, so the page says
// what it read, where from, and who signed it.
TEST_F(SoftwareUpdatePageTest, NamesTheArchiveItTrusts)
{
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(showsTitle("2 updates available"));
    ASSERT_TRUE(waitFor([&] { return driver().shows("softwareupdate:archive:suite"); }));
    EXPECT_TRUE(contains(texts("softwareupdate:archive:system"), "Mori OS 1.0.1 (trixie)"));
    EXPECT_TRUE(contains(texts("softwareupdate:archive:version"), "1.0.1"));
    EXPECT_TRUE(contains(texts("softwareupdate:archive:updater"), "3"));
    EXPECT_TRUE(contains(texts("softwareupdate:archive:address"),
                          "https://raw.githubusercontent.com/Morii-OS/mori-os/archive/debian"));
    EXPECT_TRUE(contains(texts("softwareupdate:archive:suite"), "trixie-nightly"));
    EXPECT_TRUE(contains(texts("softwareupdate:archive:architecture"), "amd64"));
    // The long fingerprint, with the short id a keyring listing shows beside it.
    EXPECT_TRUE(contains(texts("softwareupdate:archive:key"),
                          "7B5704606FCE451848A2787197CAE3EB68F8D844 (4C3F3EC1E23C384F)"));
    EXPECT_TRUE(contains(texts("softwareupdate:archive:expires"), "2027-12-27 12:00 UTC"));
    EXPECT_TRUE(contains(texts("softwareupdate:archive:checked"), "2026-12-28 02:00 UTC"));
    EXPECT_TRUE(contains(texts("softwareupdate:archive:index"),
                          "SHA-256 ba3bfadf9590342ea4be1826432c1414cf14d93e9730894e2ef2eb782139169d"));

    // The switch is the updater's own timer, and turning it off is asked for, not
    // remembered locally as a fact about the system.
    auto* daily = driver().find<SwitchRow>("softwareupdate:auto");
    ASSERT_TRUE(daily);
    EXPECT_TRUE(daily->isChecked());
    service->calls.clear();
    driver().click("softwareupdate:auto");
    ASSERT_TRUE(waitFor([&] { return service->calls == std::vector<std::string>{"SetAutomatic:0"}; }));
    ASSERT_TRUE(waitFor([&] { return !daily->isChecked(); }));

    // Nothing checked against an archive is not a page about an archive.
    service->archive.clear();
    service->fingerprint.clear();
    service->change();
    ASSERT_TRUE(waitFor([&] {
        driver().layout();
        return !driver().shows("softwareupdate:archive");
    }));
}

// What has already been done, and what a restart would come back to.
TEST_F(SoftwareUpdatePageTest, ShowsWhatItDidAndWhatWouldComeBack)
{
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(showsTitle("2 updates available"));
    ASSERT_TRUE(waitFor([&] { return driver().shows("softwareupdate:history:20261227T180000"); }));
    EXPECT_TRUE(contains(texts("softwareupdate:history:20261227T180000"), "2026-12-27 18:00 UTC"));
    EXPECT_TRUE(contains(texts("softwareupdate:history:20261227T180000"),
                          "1 package(s), 19 KB \u00b7 20261227T180000"));
    EXPECT_TRUE(contains(texts("softwareupdate:history:20261227T180000"), "ok"));
    // Mori's recovery is the previous kernel in the one root, which is what the
    // updater reported; the page repeats it rather than promising more.
    ASSERT_TRUE(driver().shows("softwareupdate:recovery"));
    const std::vector<std::string> recovery = texts("softwareupdate:recovery:text");
    ASSERT_EQ(recovery.size(), 1u);
    EXPECT_NE(recovery.front().find("fallback         yes"), std::string::npos);
    EXPECT_NE(recovery.front().find("6.12.121+deb13-amd64"), std::string::npos);

    // An older updater, or a machine that has not booted through grub-mkconfig
    // yet, has nothing to show.
    service->history.clear();
    service->recovery.clear();
    service->change();
    ASSERT_TRUE(waitFor([&] {
        driver().layout();
        return !driver().shows("softwareupdate:history") && !driver().shows("softwareupdate:recovery");
    }));
}

TEST_F(SoftwareUpdatePageTest, ShowsTheApplicationsIcons)
{
    char directory[] = "/tmp/softwareupdate-apps-XXXXXX";
    ASSERT_TRUE(mkdtemp(directory));
    const auto write = [&](const std::string& file, const std::string& lines) {
        std::ofstream(std::string(directory) + "/" + file) << "[Desktop Entry]\nType=Application\n" << lines;
    };
    // Found by its id, its program and its icon.
    write("firefox.desktop", "Name=Firefox\nExec=firefox %u\nIcon=firefox\n");
    write("org.telegram.desktop.desktop", "Name=Telegram\nExec=telegram-desktop -- %u\nIcon=telegram\n");
    write("com.anthropic.Claude.desktop", "Name=Claude\nExec=claude-desktop %U\nIcon=claude-desktop\n");
    base::EventLoop& loop = Application::instance()->loop();
    base::ApplicationRegistry::setInstance(loop, base::ApplicationRegistry::create(loop, {directory}));

    service->pending = {
        PendingEntry{"claude-desktop", "5.11492.5", "5.11500.1", 1048576},
        PendingEntry{"firefox", "160.0~build1", "161.0~build1", 1048576},
        PendingEntry{"telegram-desktop", "5.7.2+ds-2~bpo13+2", "5.8.0+ds-1~bpo13+1", 1048576},
        PendingEntry{"tzdata", "2026f-0+deb13u1", "2026g-0+deb13u1", 1048576},
    };
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(showsTitle("4 updates available"));
    const auto icon = [&](const std::string& package) {
        const std::vector<ThemeIcon*> icons = driver().findAll<ThemeIcon>("softwareupdate:icon:" + package);
        return icons.size() == 1 ? icons.front()->iconName() : std::string();
    };
    ASSERT_TRUE(waitFor([&] { return icon("firefox") == "firefox"; }));
    EXPECT_EQ(icon("telegram-desktop"), "telegram");
    EXPECT_EQ(icon("claude-desktop"), "claude-desktop");
    EXPECT_EQ(icon("tzdata"), "package-x-generic");

    scenario.reset();
    base::ApplicationRegistry::setInstance(loop, nullptr);
    std::filesystem::remove_all(directory);
}

TEST_F(SoftwareUpdatePageTest, ExplainsEachState)
{
    service->state = "checking";
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(showsTitle("Checking for updates…"));
    EXPECT_FALSE(driver().shows("softwareupdate:action"));
    EXPECT_FALSE(driver().shows("softwareupdate:list"));

    service->state = "up-to-date";
    service->pending.clear();
    service->change();
    ASSERT_TRUE(showsTitle("The system is up to date"));
    EXPECT_FALSE(driver().shows("softwareupdate:list"));
    driver().click("softwareupdate:action");
    ASSERT_TRUE(asked("Check"));

    service->state = "error";
    service->error = "Cannot download the package lists";
    service->change();
    ASSERT_TRUE(showsTitle("Cannot check for updates"));
    EXPECT_EQ(text("softwareupdate:detail"), "Cannot download the package lists");
    EXPECT_EQ(driver().text("softwareupdate:action"), "Check Now");
    EXPECT_TRUE(driver().shows("softwareupdate:action"));

    // A failure while updating says so.
    service->state = "updating";
    service->change();
    ASSERT_TRUE(showsTitle("Downloading updates…"));
    service->state = "error";
    service->error = "dpkg returned an error code (1)";
    service->change();
    ASSERT_TRUE(showsTitle("The updates could not be installed"));
    EXPECT_EQ(text("softwareupdate:detail"), "dpkg returned an error code (1)");
}

// A call the service refused is not the updater's own failure. Error is what the
// archive said, and nobody was asked anything yet, so the page shows the refusal
// and leaves the state the service is actually in: Mori's service sends
// org.mori.Services.Error.NotAuthorized when polkit says no.
TEST_F(SoftwareUpdatePageTest, SaysSoWhenTheServiceRefuses)
{
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(showsTitle("2 updates available"));
    ASSERT_TRUE(waitFor([&] { return driver().shows("softwareupdate:archive:suite"); }));

    service->deny = true;
    service->calls.clear();
    driver().click("softwareupdate:action");
    ASSERT_TRUE(waitFor([&] { return calls("Update") == 1; }));
    ASSERT_TRUE(waitFor([&] {
        driver().layout();
        return text("softwareupdate:detail").find("refused for this user") != std::string::npos;
    }));
    EXPECT_EQ(text("softwareupdate:title"), "2 updates available");
    EXPECT_TRUE(contains(texts("softwareupdate:archive:suite"), "trixie-nightly"));

    // The switch is refused the same way, and goes back to what the service says.
    service->calls.clear();
    driver().click("softwareupdate:auto");
    ASSERT_TRUE(waitFor([&] { return calls("SetAutomatic:0") == 1; }));
    EXPECT_TRUE(waitFor([&] {
        driver().layout();
        auto* row = driver().find<SwitchRow>("softwareupdate:auto");
        return row && row->isChecked();
    }));
}
