// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <gtest/gtest.h>

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "base/dbus.h"
#include "ui/application.h"

namespace settings::testing {

// What org.mori.Services.SoftwareUpdate publishes: a(package,from,to,size),
// a(package,from,to,summary,security,note), a(id,started,status,detail) and
// a(package,installed,archive).
using PendingEntry = std::tuple<std::string, std::string, std::string, std::uint32_t>;
using DetailEntry = std::tuple<std::string, std::string, std::string, std::string, bool, std::string>;
using HistoryEntry = std::tuple<std::string, std::string, std::string, std::string>;
using AheadEntry = std::tuple<std::string, std::string, std::string>;

// The updater's bus service, on a connection of its own on the test's session
// bus. The names, types and values are the ones mori-update publishes; the
// commands only record that they were asked, because what runs on a real system
// is "mori-update", tested by its own suite.
class FakeService
{
public:
    FakeService()
        : m_bus(cutefish::base::dbus::Connection::open(cutefish::base::dbus::Connection::Bus::Session,
                                                       &cutefish::ui::Application::instance()->loop()))
    {
        m_object = std::make_unique<cutefish::base::dbus::Object>(
                m_bus.get(), "/org/mori/Services/SoftwareUpdate", "org.mori.Services.SoftwareUpdate");
        m_object->addProperty("State", [this] { return state; });
        m_object->addProperty("Pending", [this] { return pending; });
        m_object->addProperty("Phase", [this] { return phase; });
        m_object->addProperty("Progress", [this] { return progress; });
        m_object->addProperty("CanCancel", [this] { return canCancel; });
        m_object->addProperty("Error", [this] { return error; });
        m_object->addProperty("Bytes", [this] { return bytes; });
        m_object->addProperty("LastCheck", [this] { return lastCheck; });
        m_object->addProperty("Archive", [this] { return archive; });
        m_object->addProperty("Suite", [this] { return suite; });
        m_object->addProperty("SuiteSource", [this] { return suiteSource; });
        m_object->addProperty("Channel", [this] { return channel; });
        m_object->addProperty("Notes", [this] { return notes; });
        m_object->addProperty("Architecture", [this] { return architecture; });
        m_object->addProperty("Fingerprint", [this] { return fingerprint; });
        m_object->addProperty("Signer", [this] { return signer; });
        m_object->addProperty("KeyExpires", [this] { return keyExpires; });
        m_object->addProperty("IndexSha256", [this] { return indexSha256; });
        m_object->addProperty("Product", [this] { return product; });
        m_object->addProperty("Version", [this] { return version; });
        m_object->addProperty("UpdaterVersion", [this] { return updaterVersion; });
        m_object->addProperty("History", [this] { return history; });
        m_object->addProperty("RestartNeeded", [this] { return restartNeeded; });
        m_object->addProperty("Automatic", [this] { return automatic; });
        m_object->addProperty("Recovery", [this] { return recovery; });
        m_object->addProperty("Release", [this] { return release; });
        m_object->addProperty("PendingDetails", [this] { return pendingDetails; });
        m_object->addProperty("SecurityCount", [this] { return securityCount; });
        m_object->addProperty("Behind", [this] { return behind; });
        m_object->addProperty("Broken", [this] { return broken; });
        m_object->addProperty("BrokenUnknown", [this] { return brokenUnknown; });
        // polkit's answer is what decides these on a real system, and a refusal is
        // a D-Bus error the page has to explain. The action ids and the wording are
        // the ones /usr/lib/mori-update/mori-update-service sends back.
        command("Refresh", "");
        command("Check", "");
        command("Update", "org.mori.services.softwareupdate.install");
        command("Cancel", "org.mori.services.softwareupdate.cancel");
        command("Restart", "org.mori.services.softwareupdate.restart");
        m_object->addMethod("SetAutomatic", "b", "", [this](cutefish::base::dbus::MethodCall& call) {
            bool enabled = false;
            call.read(enabled);
            calls.push_back(enabled ? "SetAutomatic:1" : "SetAutomatic:0");
            if (!refuse("org.mori.services.softwareupdate.configure", call)) {
                automatic = enabled;
                change();
            }
        });
        EXPECT_TRUE(m_object->publish());
        EXPECT_TRUE(m_bus->requestName("org.mori.Services"));
    }

    void change()
    {
        m_object->emitPropertiesChanged({"State",
                                         "Pending",
                                         "Phase",
                                         "Progress",
                                         "CanCancel",
                                         "Error",
                                         "Bytes",
                                         "LastCheck",
                                         "Archive",
                                         "Suite",
                                         "SuiteSource",
                                         "Architecture",
                                         "Fingerprint",
                                         "Signer",
                                         "KeyExpires",
                                         "IndexSha256",
                                         "Product",
                                         "Version",
                                         "UpdaterVersion",
                                         "History",
                                         "RestartNeeded",
                                         "Automatic",
                                         "Recovery",
                                         "Release",
                                         "PendingDetails",
                                         "SecurityCount",
                                         "Behind",
                                         "Broken",
                                         "BrokenUnknown",
                                         "Channel",
                                         "Notes"});
    }

    // Set before a command is clicked to make the service answer the way polkit's
    // "no" makes it answer.
    bool deny = false;

    std::string state = "available";
    std::vector<PendingEntry> pending = {
        {"mori-desktop", "1.0.0", "1.0.1", 1048576},
        {"mori-update", "2", "3", 3145728},
    };
    std::string phase = "downloading";
    int32_t progress = -1;
    bool canCancel = false;
    std::string error;
    std::uint32_t bytes = 1048576 + 3145728;
    std::string lastCheck = "2026-12-28T02:00:00+00:00";
    std::string archive = "https://raw.githubusercontent.com/Morii-OS/mori-os/archive/debian";
    std::string suite = "trixie-nightly";
    // How the updater came to name that suite: "apt" reads it off the machine's own apt
    // sources, "config" was written down by hand, "default" means nothing here names a Mori
    // archive. The fake defaults to the first because that is what an installed system is.
    std::string suiteSource = "apt";
    std::string architecture = "amd64";
    std::string fingerprint = "7B5704606FCE451848A2787197CAE3EB68F8D844";
    std::string signer = "4C3F3EC1E23C384F";
    std::string keyExpires = "2027-12-27T12:00:00Z";
    // Which channel this machine follows, as the updater derives it from the suite in the apt
    // source. It is published apart from the index's own claim (release["channel"]) because the
    // two disagreeing is a refusal, and a page can only show that if both survive to it.
    std::string channel = "nightly";
    // Why an update cannot be installed, in the updater's words. Empty means nothing refuses.
    std::vector<std::string> notes;
    std::string indexSha256 = "ba3bfadf9590342ea4be1826432c1414cf14d93e9730894e2ef2eb782139169d";
    std::string product = "Mori OS 1.0.1 (trixie)";
    std::string version = "1.0.1";
    std::string updaterVersion = "3";
    std::vector<HistoryEntry> history = {
        {"20261227T180000", "2026-12-27T18:00:00+00:00", "ok", "1 package(s), 19 KB"},
    };
    bool restartNeeded = false;
    bool automatic = true;
    std::string recovery = "running kernel   6.12.122+deb13-amd64\n"
                           "  entry           Mori OS, with Linux 6.12.122+deb13-amd64\n"
                           "  entry           Mori OS, with Linux 6.12.121+deb13-amd64\n"
                           "fallback         yes, 6.12.121+deb13-amd64, 6.12.122+deb13-amd64";
    // Mori's release, as the signed index named it: what the updater read out of the Release
    // file its own key signed rather than a version compiled into an application. A test that
    // wants an archive predating release identity clears it.
    std::map<std::string, std::string> release = {
        {"version", "1.2.0"},
        {"name", "Mori OS 1.2.0 Validation"},
        {"channel", "nightly"},
        {"notes", "https://github.com/Morii-OS/mori-os/releases/tag/morios-1.2.0"},
        {"date", "2026-12-28"},
        {"origin", "Mori OS"},
        {"label", "Mori OS"},
        {"suite", "trixie-nightly"},
        {"codename", "trixie"},
        {"index_date", "2026-12-28T08:00:00+00:00"},
    };
    // Mori 1.1's updater publishes no PendingDetails, so the fake starts as it does and a
    // page reading only Pending keeps working; the tests that want the wider service say so.
    std::vector<DetailEntry> pendingDetails;
    int32_t securityCount = 0;
    std::vector<AheadEntry> behind;
    std::vector<std::string> broken;
    std::string brokenUnknown;
    std::vector<std::string> calls;

private:
    // True when the command was refused, having replied the error. An empty action
    // means the method needs no permission and always answers.
    bool refuse(const char* action, cutefish::base::dbus::MethodCall& call)
    {
        if (!deny || !action || !*action)
            return false;
        call.replyError("org.mori.Services.Error.NotAuthorized",
                        std::string(action) + " was refused for this user");
        return true;
    }

    void command(const char* name, const char* action)
    {
        m_object->addMethod(name, std::string(), std::string(), [this, name, action](
                cutefish::base::dbus::MethodCall& call) {
            calls.push_back(name);
            if (!refuse(action, call))
                call.reply();
        });
    }

    std::unique_ptr<cutefish::base::dbus::Connection> m_bus;
    std::unique_ptr<cutefish::base::dbus::Object> m_object;
};

} // namespace settings::testing
