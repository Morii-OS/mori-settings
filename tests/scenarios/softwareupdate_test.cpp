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
using settings::testing::DetailEntry;
using settings::testing::AheadEntry;

namespace {

bool waitFor(const std::function<bool()>& condition, std::chrono::milliseconds timeout = 5s)
{
    return TestDriver::waitFor(condition, timeout);
}

bool contains(const std::vector<std::string>& texts, const std::string& wanted)
{
    return std::find(texts.begin(), texts.end(), wanted) != texts.end();
}

// A wrapped or elided label often holds more than the phrase a test is looking for, so
// some checks ask whether any of a view's texts contains it rather than equals it.
bool anyContains(const std::vector<std::string>& texts, const std::string& wanted)
{
    for (const std::string& one : texts) {
        if (one.find(wanted) != std::string::npos)
            return true;
    }
    return false;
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

    // The page describes the release before it lists the packages, so a control below that
    // account is reached the way a person reaches it: scroll the page until the control shows
    // whole, then click it.
    void clickOnPage(const std::string& name)
    {
        scrollTo(driver(), "page:softwareupdate", name);
        driver().click(name);
    }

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
    // Everything a release section shows, as one string: the heading and the body of the
    // section named, so a test can ask what order the lines came in rather than which widget
    // happened to hold them.
    std::string proseOf(const std::string& name)
    {
        std::string all;
        for (const std::string& one : driver().texts(name))
            all += one + "\n";
        return all;
    }
    // The value column of a read-only line: an InfoRow's own label is the name of the line
    // and the text after it is what the updater reported, so a test comparing two values
    // compares those rather than the whole rows.
    std::string valueOf(const std::string& name)
    {
        const std::vector<std::string> all = driver().texts(name);
        return all.empty() ? std::string{} : all.back();
    }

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
    clickOnPage("softwareupdate:check");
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
    clickOnPage("softwareupdate:autoSwitch");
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

    // Refused, and told why. The update exists and this machine has a reason not to take it,
    // which is neither "up to date" nor a fault to diagnose.
    service->state = "blocked";
    service->error.clear();
    service->notes = {"there is not enough free space for this update (the 1.0 GiB download plus "
                     "the 1.0 GiB copy kept for rollback, on the filesystem holding "
                     "/var/cache/apt/archives: needs 1.1 GiB free, 40.0 MiB is free)"};
    service->change();
    // Pending was cleared for the up-to-date step above, so nothing is on offer here and the
    // page says the refusal rather than promising an update that is not listed.
    ASSERT_TRUE(showsTitle("The archive is not one this machine will install from"));
    service->pending = {{"mori-compositor", "1.3.0", "1.4.0", 1024},
                        {"mori-settings", "1.3.0", "1.4.0", 2048}};
    service->change();
    ASSERT_TRUE(showsTitle("An update is available and cannot be installed yet"));
    ASSERT_TRUE(waitFor([&] { return driver().shows("softwareupdate:blocked:reasons"); }));
    EXPECT_TRUE(anyContains(texts("softwareupdate:blocked:reasons"), "not enough free space"));
    // Nothing is offered for an install the updater would refuse the moment it is asked, so the
    // package list and its button are gone; what is left is the reason and a re-check.
    EXPECT_FALSE(driver().shows("softwareupdate:list"));
    EXPECT_EQ(driver().text("softwareupdate:action"), "Check Now");
    service->calls.clear();
    driver().click("softwareupdate:action");
    ASSERT_TRUE(asked("Check"));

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
    clickOnPage("softwareupdate:autoSwitch");
    ASSERT_TRUE(waitFor([&] { return calls("SetAutomatic:0") == 1; }));
    EXPECT_TRUE(waitFor([&] {
        driver().layout();
        auto* row = driver().find<SwitchRow>("softwareupdate:auto");
        return row && row->isChecked();
    }));
}

// What the archive offers as a release, in the archive's own words. The version a person is
// offered has to come from the index Mori signed rather than from a string in the application,
// so the test moves what the service publishes and follows what the page says.
TEST_F(SoftwareUpdatePageTest, NamesTheReleaseTheArchiveOffered)
{
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(showsTitle("2 updates available"));
    ASSERT_TRUE(waitFor([&] { return driver().shows("softwareupdate:release:available"); }));
    EXPECT_TRUE(contains(texts("softwareupdate:release:available"), "1.2.0"));
    EXPECT_TRUE(contains(texts("softwareupdate:release:name"), "Mori OS 1.2.0 Validation"));
    EXPECT_TRUE(contains(texts("softwareupdate:release:channel"), "nightly"));
    EXPECT_TRUE(anyContains(texts("softwareupdate:release:released"), "2026-12-28"));
    EXPECT_TRUE(anyContains(texts("softwareupdate:release:notes"),
                            "https://github.com/Morii-OS/mori-os/releases/tag/morios-1.2.0"));
    EXPECT_TRUE(driver().shows("softwareupdate:release:notes-button"));
    // The installed version is a line of its own, so the two cannot be read as one number.
    EXPECT_TRUE(contains(texts("softwareupdate:archive:version"), "1.0.1"));
    EXPECT_NE(valueOf("softwareupdate:release:available"), valueOf("softwareupdate:archive:version"));

    // A newer publish moves the offer with nothing else changed.
    service->release["version"] = "1.2.1";
    service->release["notes"] = "https://github.com/Morii-OS/mori-os/releases/tag/morios-1.2.1";
    service->change();
    ASSERT_TRUE(waitFor([&] {
        driver().layout();
        return contains(texts("softwareupdate:release:available"), "1.2.1")
                && anyContains(texts("softwareupdate:release:notes"), "morios-1.2.1");
    }));

    // An archive published before Mori stamped a release into it has nothing to say, and the
    // page says nothing rather than showing a release with a blank version.
    service->release.clear();
    service->change();
    ASSERT_TRUE(waitFor([&] {
        driver().layout();
        return !driver().shows("softwareupdate:release");
    }));
}

// A machine that was moved to the stable channel has trixie-stable in its apt source, and the
// updater reads it from there. The page used to show whatever suite mori-update was built with,
// so a machine on stable was told it was on nightly and that no archive matched it - a working
// system reading as a broken one. The suite and the channel are the same fact and have to agree.
TEST_F(SoftwareUpdatePageTest, ShowsTheSuiteThisMachineActuallyFollows)
{
    service->suite = "trixie-stable";
    service->suiteSource = "apt";
    service->channel = "stable";
    // A stable machine's archive calls itself stable too. Where the two disagree the page says
    // both, which is the disagreement test below; here the facts agree and the line is simply
    // the channel.
    service->release["channel"] = "stable";
    service->release["suite"] = "trixie-stable";
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(waitFor([&] { return driver().shows("softwareupdate:archive:suite"); }));
    EXPECT_TRUE(contains(texts("softwareupdate:archive:suite"), "trixie-stable"));
    EXPECT_FALSE(anyContains(texts("softwareupdate:archive:suite"), "nightly"));
    EXPECT_TRUE(contains(texts("softwareupdate:release:channel"), "stable"));
    EXPECT_FALSE(anyContains(texts("softwareupdate:release:channel"), "nightly"));
    // A suite read off the machine needs no qualification: saying where it came from every
    // time would be noise on the one answer that is simply the machine's own.

    // Nothing on the machine names a Mori archive, so the updater is on its fallback. That is
    // not a channel the person chose and must not be shown as one.
    service->suite = "trixie-nightly";
    service->suiteSource = "default";
    service->channel = "";
    service->change();
    ASSERT_TRUE(waitFor([&] { return anyContains(texts("softwareupdate:archive:suite"), "fallback"); }));

    // A suite someone wrote down by hand is still the suite, and still worth labelling.
    service->suiteSource = "config";
    service->change();
    ASSERT_TRUE(waitFor([&] { return anyContains(texts("softwareupdate:archive:suite"), "set by hand"); }));
}

// Which release channel a machine follows is the suite in its apt source, and what the archive
// calls itself is a value inside the signature. They are two different facts, and the page has to
// be able to show one against the other, because a stable machine being handed a nightly index is
// an update that will not happen and a person who is told nothing has no way to find that out.
TEST_F(SoftwareUpdatePageTest, SaysWhichChannelThisMachineFollows)
{
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(showsTitle("2 updates available"));
    // The machine and the archive agree, so the row says one thing and nothing is refused.
    EXPECT_TRUE(contains(texts("softwareupdate:release:channel"), "nightly"));
    EXPECT_FALSE(contains(texts("softwareupdate:release:channel"), "calls itself"));
    EXPECT_FALSE(driver().shows("softwareupdate:blocked:reasons"));

    service->state = "blocked";
    service->channel = "stable";
    service->notes = {"this machine follows the stable channel (suite trixie-stable), and "
                      "https://cdn.morii-os.dev/mori-os publishes nightly. Nothing was offered.",
                      "the stable channel was published version 1.4.0~rc1, which is a pre-release."};
    service->change();
    ASSERT_TRUE(waitFor([&] { return driver().shows("softwareupdate:blocked:reasons"); }));
    // Both names on the one line, so which of the two is the odd one out is readable.
    EXPECT_TRUE(anyContains(texts("softwareupdate:release:channel"), "stable"));
    EXPECT_TRUE(anyContains(texts("softwareupdate:release:channel"), "calls itself nightly"));
    // Each reason the updater gave is its own line, in its own words, and none of them merged
    // into a paragraph a person has to read to find the one they can act on.
    // Read from the card, so every reason is there rather than the first one the name
    // finds. A row's own title label is empty here - the reason is the body under it -
    // and an empty string is not a reason.
    std::vector<std::string> reasons;
    for (const std::string& one : texts("softwareupdate:blocked:reasons"))
        if (!one.empty())
            reasons.push_back(one);
    EXPECT_EQ(reasons.size(), 2u) << reasons.size();
    EXPECT_TRUE(anyContains(reasons, "follows the stable channel"));
    EXPECT_TRUE(anyContains(reasons, "is a pre-release"));
    // The install is not offered, because the updater would refuse it.
    EXPECT_FALSE(driver().shows("softwareupdate:list"));
}

// Everything the release section says about what a release contains is a value the archive
// published inside its signature. The page writes none of it: a Mori 1.2 index says nothing
// about itself, and a page with something to say in that space would be a page making things
// up about a release it has not been told about.
TEST_F(SoftwareUpdatePageTest, ShowsWhatTheSignedIndexSaysIsInTheRelease)
{
    service->release["intro"] = "A release that describes itself before anybody installs it.";
    service->release["features"] = "The dock sets its icon size and its background size apart.\n"
                                   "The About page shows the Mori Bloom.";
    service->release["improvements"] = "The update page says which release it is offering.";
    service->release["fixes"] = "Changing one dock size no longer overwrites the other.";
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(waitFor([&] { return driver().shows("softwareupdate:release:features"); }));

    EXPECT_TRUE(anyContains(texts("softwareupdate:release:name"), "Mori OS 1.2.0 Validation"));
    EXPECT_TRUE(anyContains(texts("softwareupdate:release:intro"),
                            "A release that describes itself before anybody installs it."));
    // One bullet per line, in the order the index numbered them: the page does not sort a
    // release's own list, which would be the page deciding what matters first.
    const std::string prose = proseOf("softwareupdate:release:features");
    EXPECT_TRUE(prose.find("\u2022 The dock sets its icon size and its background size apart.")
                != std::string::npos) << prose;
    EXPECT_TRUE(prose.find("\u2022 The About page shows the Mori Bloom.") != std::string::npos) << prose;
    EXPECT_LT(prose.find("The dock sets"), prose.find("The About page shows")) << prose;
    EXPECT_TRUE(anyContains(texts("softwareupdate:release:improvements"),
                            "\u2022 The update page says which release it is offering."));
    EXPECT_TRUE(anyContains(texts("softwareupdate:release:fixes"),
                            "\u2022 Changing one dock size no longer overwrites the other."));
    // Two pending packages, 1 MB and 3 MB, as the index weighed them.
    EXPECT_TRUE(contains(texts("softwareupdate:release:size"), "4 MB"));

    // A newer release replaces the words as it replaces the version, and the fold a person
    // left open on the old list is not carried over as a decision about the new one.
    service->release["version"] = "1.3.0";
    service->release["features"] = "Something else entirely.";
    service->change();
    ASSERT_TRUE(waitFor([&] {
        driver().layout();
        return contains(texts("softwareupdate:release:available"), "1.3.0");
    }));
    EXPECT_TRUE(anyContains(texts("softwareupdate:release:features"), "\u2022 Something else entirely."));
}

// More lines than the page shows at once stay on the page - behind one click, rather than
// scrolled past or, worse, dropped. The fold is what keeps the section from being the wall of
// text the page exists to avoid.
TEST_F(SoftwareUpdatePageTest, FoldsAReleaseTooLongToShowAtOnce)
{
    std::string features;
    for (int n = 1; n <= 6; ++n) {
        if (n != 1)
            features += '\n';
        features += "Feature " + std::to_string(n);
    }
    service->release["features"] = features;
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(waitFor([&] { return driver().shows("softwareupdate:release:features:more"); }));

    const std::string folded = proseOf("softwareupdate:release:features");
    EXPECT_TRUE(folded.find("\u2022 Feature 4") != std::string::npos) << folded;
    EXPECT_TRUE(folded.find("\u2022 Feature 5") == std::string::npos) << folded;
    EXPECT_TRUE(anyContains(texts("softwareupdate:release:features:more"), "Show 2 more"));

    ASSERT_TRUE(scrollTo(driver(), "page:softwareupdate", "softwareupdate:release:features:more"));
    driver().click("softwareupdate:release:features:more");
    ASSERT_TRUE(waitFor([&] {
        driver().layout();
        return proseOf("softwareupdate:release:features").find("\u2022 Feature 6") != std::string::npos;
    }));
    EXPECT_TRUE(anyContains(texts("softwareupdate:release:features:more"), "Show less"));

    driver().click("softwareupdate:release:features:more");
    ASSERT_TRUE(waitFor([&] {
        driver().layout();
        return proseOf("softwareupdate:release:features").find("\u2022 Feature 5") == std::string::npos;
    }));

    // A list the page can show whole gets no fold at all: a control that hides nothing is a
    // thing to click and be disappointed by.
    service->release["features"] = "One feature only.";
    service->change();
    ASSERT_TRUE(waitFor([&] {
        driver().layout();
        return !driver().shows("softwareupdate:release:features:more");
    }));
    EXPECT_TRUE(driver().shows("softwareupdate:release:features"));
}

// The empty case, which is the common one until a release is published that describes itself:
// an index that names a release and nothing else. The section keeps the metadata it has and
// says out loud that the release says no more, rather than showing four headings with nothing
// under them or pretending the section has nothing to report.
TEST_F(SoftwareUpdatePageTest, SaysOutLoudWhenTheReleaseSaysNothing)
{
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(waitFor([&] { return driver().shows("softwareupdate:release:available"); }));
    EXPECT_TRUE(driver().shows("softwareupdate:release:silent"));
    EXPECT_TRUE(anyContains(texts("softwareupdate:release:silent"), "does not describe itself"));
    for (const char* name : {"softwareupdate:release:features",
                             "softwareupdate:release:improvements",
                             "softwareupdate:release:fixes",
                             "softwareupdate:release:security"}) {
        SCOPED_TRACE(name);
        EXPECT_FALSE(driver().shows(name));
    }
    // The version the archive offered is still the version the archive offered.
    EXPECT_TRUE(contains(texts("softwareupdate:release:available"), "1.2.0"));
    EXPECT_TRUE(contains(texts("softwareupdate:release:channel"), "nightly"));
}

// A signed index is authenticated, not necessarily tidy. Lines that are blank are not items,
// and a line padded with spaces is the same claim as one without them - the page shows what
// the release said, not the whitespace a file happened to carry.
TEST_F(SoftwareUpdatePageTest, ReadsUntidyReleaseProseForWhatItMeans)
{
    service->release["features"] = "\n   \t\n  \n";
    service->release["fixes"] = "   Padded on both sides.   \n\n";
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(waitFor([&] {
        driver().layout();
        return driver().shows("softwareupdate:release:fixes");
    }));
    EXPECT_TRUE(anyContains(texts("softwareupdate:release:fixes"), "\u2022 Padded on both sides."));
    // A section of nothing but blank lines is a section the release did not write.
    EXPECT_FALSE(driver().shows("softwareupdate:release:features"));
    // ... and the page still has the fix to show, so it does not claim the release is silent.
    EXPECT_FALSE(driver().shows("softwareupdate:release:silent"));
}

// Security fixes on this machine, from the flag the index carried for each pending package.
// The heading is only there when something is under it, and what is under it names the
// package and the finding it closes rather than the page's opinion about the package.
TEST_F(SoftwareUpdatePageTest, ListsTheSecurityFixesPendingOnThisMachine)
{
    service->pendingDetails = {
        DetailEntry{"mori-desktop", "1.0.0", "1.0.1", "Mori OS desktop metapackage", true,
                    "CVE-2026-2546"},
        DetailEntry{"mori-update", "2", "3", "Mori's signed update checker and installer", false, ""},
    };
    service->securityCount = 1;
    service->release["fixes"] = "A fix the release wrote itself.";
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(waitFor([&] { return driver().shows("softwareupdate:release:security"); }));
    const std::string prose = proseOf("softwareupdate:release:security");
    EXPECT_TRUE(prose.find("\u2022 mori-desktop \u00b7 CVE-2026-2546") != std::string::npos) << prose;
    // An unflagged package is not a security fix, however much its update looks like one.
    EXPECT_TRUE(prose.find("mori-update") == std::string::npos) << prose;
    // The release's own bug fixes and the machine's security fixes are different claims and
    // are not put under one heading.
    EXPECT_TRUE(anyContains(texts("softwareupdate:release:fixes"),
                            "\u2022 A fix the release wrote itself."));
}

// Mori 1.1's updater published a security count and no package details. The count is still
// worth showing - a person deciding whether to install wants to know one of these closes a
// finding - and naming no package is better than guessing which one it was.
TEST_F(SoftwareUpdatePageTest, FallsBackToTheCountWhenNoPackageIsFlaggedByName)
{
    service->pendingDetails = {};
    service->securityCount = 2;
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(waitFor([&] { return driver().shows("softwareupdate:release:security"); }));
    EXPECT_TRUE(anyContains(texts("softwareupdate:release:security"), "2 pending updates"));
    EXPECT_FALSE(anyContains(texts("softwareupdate:release:security"), "mori-desktop"));
}

// The release description belongs to the archive, not to the command that is running: a check
// in progress, an update downloading and a failure to reach the archive all leave the offer and
// its prose standing, while the status line says what is happening. Erasing the description on a
// state change would make the page say "the archive names no release" about an archive it is in
// the middle of reading.
TEST_F(SoftwareUpdatePageTest, KeepsDescribingTheReleaseThroughCheckingAndError)
{
    service->release["features"] = "A feature worth reading about mid-download.";
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(waitFor([&] { return driver().shows("softwareupdate:release:features"); }));

    service->state = "checking";
    service->change();
    ASSERT_TRUE(showsTitle("Checking for updates\u2026"));
    EXPECT_TRUE(driver().shows("softwareupdate:release:features"));
    EXPECT_TRUE(anyContains(texts("softwareupdate:release:features"),
                            "\u2022 A feature worth reading about mid-download."));

    service->state = "updating";
    service->phase = "installing";
    service->change();
    ASSERT_TRUE(showsTitle("Installing updates\u2026"));
    EXPECT_TRUE(driver().shows("softwareupdate:release:features"));

    service->state = "error";
    service->error = "The archive could not be reached.";
    service->change();
    ASSERT_TRUE(showsTitle("The updates could not be installed"));
    // The failure is said, and it is not made into a statement about the release.
    EXPECT_TRUE(anyContains(texts("softwareupdate:detail"), "The archive could not be reached."));
    EXPECT_TRUE(driver().shows("softwareupdate:release:features"));
    EXPECT_FALSE(driver().shows("softwareupdate:release:silent"));
}

// The pending list as Mori's updater describes it: the flag the signed index carried, on the
// row of the package it belongs to, and never a guess from a name.
TEST_F(SoftwareUpdatePageTest, CountsTheSecurityFixesTheIndexFlagged)
{
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(showsTitle("2 updates available"));
    // Nothing was flagged, so nothing is claimed: the page does not decide on its own that an
    // update looks security-shaped.
    EXPECT_FALSE(driver().shows("softwareupdate:security:mori-update"));
    EXPECT_FALSE(anyContains(texts("softwareupdate:detail"), "security"));

    service->pendingDetails = {
        DetailEntry{"mori-desktop", "1.0.0", "1.0.1", "Mori OS desktop metapackage", false, ""},
        DetailEntry{"mori-update", "2", "3", "Mori's signed update checker and installer", true,
                    "CVE-2026-2546"},
    };
    service->securityCount = 1;
    service->change();
    ASSERT_TRUE(waitFor([&] {
        driver().layout();
        return anyContains(texts("softwareupdate:detail"), "1 of them fixes a security problem");
    }));
    // The badge is on the flagged package's own row, with the index's note beside it, and not
    // on the other one.
    EXPECT_TRUE(anyContains(texts("softwareupdate:security:mori-update"), "CVE-2026-2546"));
    EXPECT_FALSE(driver().shows("softwareupdate:security:mori-desktop"));

    // A flag with no note is still said, in the page's own words.
    service->pendingDetails[1] = DetailEntry{"mori-update", "2", "3",
                                             "Mori's signed update checker and installer", true, ""};
    service->change();
    ASSERT_TRUE(waitFor([&] {
        driver().layout();
        return contains(texts("softwareupdate:security:mori-update"), "Security update");
    }));

    // Descriptions come when they are asked for, and go back again; the list stays scannable
    // until somebody wants to read it.
    EXPECT_FALSE(driver().shows("softwareupdate:summary:mori-desktop"));
    clickOnPage("softwareupdate:details");
    ASSERT_TRUE(waitFor([&] {
        driver().layout();
        return contains(texts("softwareupdate:summary:mori-desktop"), "Mori OS desktop metapackage");
    }));
    EXPECT_EQ(text("softwareupdate:details"), "Hide Details");
    clickOnPage("softwareupdate:details");
    ASSERT_TRUE(waitFor([&] {
        driver().layout();
        return !driver().shows("softwareupdate:summary:mori-desktop");
    }));
    EXPECT_EQ(text("softwareupdate:details"), "View Details");

    // A service that publishes only Pending - Mori 1.1's updater - still gets a list of
    // packages with their versions, which is what a machine about to upgrade through this page
    // has to offer.
    service->pendingDetails.clear();
    service->securityCount = 0;
    service->change();
    ASSERT_TRUE(waitFor([&] {
        driver().layout();
        return driver().shows("softwareupdate:name:mori-desktop")
                && driver().showsText("1.0.0 \u2192 1.0.1") && driver().shows("softwareupdate:list");
    }));
}

// mori-update refuses to install over packages dpkg left half-configured, and over a dpkg that
// will not answer at all. The page says the same thing before the button is pressed, in the
// two different sentences the two situations deserve.
TEST_F(SoftwareUpdatePageTest, SaysWhenTheSystemIsNotInTheStateToInstall)
{
    service->broken = {"cutefish-shell"};
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(showsTitle("2 updates available"));
    ASSERT_TRUE(waitFor([&] { return driver().shows("softwareupdate:broken:cutefish-shell"); }));
    EXPECT_TRUE(driver().shows("softwareupdate:broken"));
    EXPECT_FALSE(driver().shows("softwareupdate:broken:why"));
    EXPECT_TRUE(anyContains(texts("softwareupdate:detail"),
                            "1 package is not fully installed, so updates will not install"));

    service->broken.push_back("cutefish-core");
    service->change();
    ASSERT_TRUE(waitFor([&] {
        driver().layout();
        return driver().shows("softwareupdate:broken:cutefish-core")
                && anyContains(texts("softwareupdate:detail"), "2 packages are not fully installed");
    }));

    // Nothing broken, and the section is gone rather than sitting there empty.
    service->broken.clear();
    service->change();
    ASSERT_TRUE(waitFor([&] {
        driver().layout();
        return !driver().shows("softwareupdate:broken");
    }));

    // An updater that could not look is not an updater that found nothing, and the difference
    // is the whole message: the reason dpkg gave is shown in dpkg's words.
    service->brokenUnknown = "dpkg-query: wait, cannot open /var/lib/dpkg/lock-frontend";
    service->change();
    ASSERT_TRUE(waitFor([&] {
        driver().layout();
        return driver().shows("softwareupdate:broken:why")
                && anyContains(texts("softwareupdate:broken:why"), "lock-frontend")
                && anyContains(texts("softwareupdate:detail"),
                               "until the package system can be checked");
    }));
}

// A package this machine has more of than the archive does is not an update, and the page says
// why it is being left alone rather than leaving a pending count to be guessed at.
TEST_F(SoftwareUpdatePageTest, SaysWhenTheArchiveIsBehindTheSystem)
{
    service->behind = {AheadEntry{"mori-desktop", "1.2.0+local1", "1.1+git20261226134006"}};
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(showsTitle("2 updates available"));
    ASSERT_TRUE(waitFor([&] { return driver().shows("softwareupdate:behind:mori-desktop"); }));
    EXPECT_TRUE(anyContains(texts("softwareupdate:behind:mori-desktop"), "1.2.0+local1 installed"));
    EXPECT_TRUE(anyContains(texts("softwareupdate:behind:mori-desktop"), "1.1+git20261226134006"));
    // Still two updates and one package named here, not three.
    EXPECT_TRUE(driver().shows("softwareupdate:name:mori-desktop"));

    service->behind.clear();
    service->change();
    ASSERT_TRUE(waitFor([&] {
        driver().layout();
        return !driver().shows("softwareupdate:behind");
    }));
}

// The notes field is a URL from an index - signed, but still a URL. Only Mori's own release
// pages are offered; anything else is said out loud rather than turned into a button.
TEST_F(SoftwareUpdatePageTest, OffersOnlyMorisOwnNotesLink)
{
    ASSERT_TRUE(openPage());
    ASSERT_TRUE(waitFor([&] { return driver().shows("softwareupdate:release:notes"); }));

    // The updater drops a foreign notes field and records it as rejected.
    service->release["notes"] = "https://example.com/mori/release";
    service->release["notes_rejected"] = "https://example.com/mori/release";
    service->change();
    ASSERT_TRUE(waitFor([&] {
        driver().layout();
        return !driver().shows("softwareupdate:release:notes")
                && !driver().shows("softwareupdate:release:notes-row")
                && driver().shows("softwareupdate:release:notes-problem");
    }));
    EXPECT_TRUE(anyContains(texts("softwareupdate:release:notes-problem"), "not a Mori release page"));
    EXPECT_TRUE(anyContains(texts("softwareupdate:release:notes-problem"), "https://example.com/mori/release"));

    // A Mori repository page that is not a release page is refused the same way, for the same
    // reason: the path is what is allowlisted, not the host.
    service->release["notes"] = "https://github.com/Morii-OS/mori-os/issues/12";
    service->release["notes_rejected"] = "https://github.com/Morii-OS/mori-os/issues/12";
    service->change();
    ASSERT_TRUE(waitFor([&] {
        driver().layout();
        return !driver().shows("softwareupdate:release:notes-row");
    }));

    // Back to a release page and the offer returns, with the refusal taken away with it.
    service->release["notes"] = "https://github.com/Morii-OS/mori-os/releases/download/morios-1.2.0/notes.md";
    service->release.erase("notes_rejected");
    service->change();
    ASSERT_TRUE(waitFor([&] {
        driver().layout();
        return driver().shows("softwareupdate:release:notes-button");
    }));
    EXPECT_TRUE(anyContains(texts("softwareupdate:release:notes"),
                            "https://github.com/Morii-OS/mori-os/releases/download/morios-1.2.0/notes.md"));
}

// Pressing View Release Notes hands the address to whatever this desktop uses for web links;
// Settings fetches nothing and renders nothing itself. Where no application opens links, the
// page says so and leaves the address readable rather than failing quietly.
TEST_F(SoftwareUpdatePageTest, HandsTheNotesToWhateverOpensLinks)
{
    char directory[] = "/tmp/softwareupdate-notes-XXXXXX";
    ASSERT_TRUE(mkdtemp(directory));
    base::EventLoop& loop = Application::instance()->loop();
    base::ApplicationRegistry::setInstance(loop, base::ApplicationRegistry::create(loop, {directory}));

    ASSERT_TRUE(openPage());
    ASSERT_TRUE(waitFor([&] { return driver().shows("softwareupdate:release:notes-button"); }));
    clickOnPage("softwareupdate:release:notes-button");
    // An empty applications directory: nothing here opens https.
    ASSERT_TRUE(waitFor([&] {
        driver().layout();
        return driver().shows("softwareupdate:release:notes-problem");
    }, 15s));
    EXPECT_TRUE(anyContains(texts("softwareupdate:release:notes-problem"),
                            "https://github.com/Morii-OS/mori-os/releases/tag/morios-1.2.0"));

    scenario.reset();
    base::ApplicationRegistry::setInstance(loop, nullptr);
    std::filesystem::remove_all(directory);
}
