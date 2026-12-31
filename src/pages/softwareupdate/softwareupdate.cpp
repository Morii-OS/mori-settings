// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "pages/softwareupdate/softwareupdate.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string_view>
#include <tuple>
#include <vector>

using namespace cutefish::base;

namespace settings {

static constexpr const char* kService = "org.mori.Services";
static constexpr const char* kPath = "/org/mori/Services/SoftwareUpdate";
static constexpr const char* kInterface = "org.mori.Services.SoftwareUpdate";

static dbus::Connection* s_bus = nullptr;

static SoftwareUpdate::State stateFromName(const std::string& name)
{
    if (name == "checking")
        return SoftwareUpdate::State::Checking;
    if (name == "up-to-date")
        return SoftwareUpdate::State::UpToDate;
    if (name == "available")
        return SoftwareUpdate::State::Available;
    if (name == "updating")
        return SoftwareUpdate::State::Updating;
    if (name == "restart")
        return SoftwareUpdate::State::RestartSuggested;
    if (name == "blocked")
        return SoftwareUpdate::State::Blocked;
    if (name == "error")
        return SoftwareUpdate::State::Error;
    return SoftwareUpdate::State::Unknown;
}

SoftwareUpdate::SoftwareUpdate()
    : m_service(bus(), kService, kPath, kInterface)
{
    dbus::Connection* connection = m_service.connection();
    if (!connection)
        return;
    // The service asks polkit about the caller, and an answer of "yes, once you
    // prove you are the administrator" is a prompt the session agent has to be
    // allowed to show. Without this the call is refused before anybody is asked.
    m_service.setInteractiveAuthorizationAllowed(true);
    m_changedMatch = m_service.onPropertiesChanged(
            [this](const dbus::VariantMap& changed, const std::vector<std::string>&) { apply(changed); });
    m_watch = connection->watchName(kService, [this](const std::string& owner) {
        if (!owner.empty())
            reload();
    });
}

void SoftwareUpdate::refresh()
{
    command("Refresh");
}

void SoftwareUpdate::check()
{
    command("Check");
}

void SoftwareUpdate::update()
{
    command("Update");
}

void SoftwareUpdate::cancel()
{
    command("Cancel");
}

void SoftwareUpdate::restart()
{
    command("Restart");
}

void SoftwareUpdate::setAutomatic(bool enabled)
{
    m_command = m_service.callAsync("SetAutomatic", [this, enabled](const dbus::Reply& reply) {
        refused(reply, "change whether updates are checked daily");
        // The timer answers slowly, so say what was asked now rather than leave the
        // switch on the answer from before it.
        if (!reply.isError()) {
            m_automatic = enabled;
            changed.emit();
        }
    }, enabled);
}

void SoftwareUpdate::command(const std::string& method)
{
    m_command = m_service.callAsync(method, [this, method](const dbus::Reply& reply) {
        refused(reply, method.c_str());
    });
}

// A command can be refused before the updater runs: polkit says the caller may not
// install, or the service is not there to be started. That is not the Error
// property, which is what the updater said about the archive, and the page has to
// tell the two apart - one is a person with no permission, the other a failed
// download.
void SoftwareUpdate::refused(const dbus::Reply& reply, const char* what)
{
    if (!reply.isError())
        return;
    m_problem = reply.error().message;
    fprintf(stderr, "Software Update: could not %s: %s\n", what, m_problem.c_str());
    changed.emit();
}

std::string SoftwareUpdate::releaseField(const char* key) const
{
    const auto it = m_release.find(key);
    return it == m_release.end() ? std::string() : it->second;
}

// mori-update keeps a notes field only when it is an https link to Mori's own release
// pages and drops it otherwise; the page repeats the test rather than assuming it is
// talking to that version of the service, because this is the string it hands to a browser.
std::string SoftwareUpdate::releaseNotes() const
{
    static constexpr std::string_view kPrefix = "https://github.com/Morii-OS/mori-os/releases/";
    const std::string notes = releaseField("notes");
    if (notes.rfind(kPrefix, 0) != 0)
        return std::string();
    const std::string rest = notes.substr(kPrefix.size());
    if (rest.rfind("tag/", 0) != 0 && rest.rfind("download/", 0) != 0)
        return std::string();
    for (const char c : rest) {
        const bool allowed = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')
                || c == '.' || c == '_' || c == '/' || c == '-';
        if (!allowed)
            return std::string();
    }
    return notes;
}

dbus::Connection* SoftwareUpdate::bus()
{
    return s_bus ? s_bus : dbus::Connection::system();
}

void SoftwareUpdate::setBus(dbus::Connection* bus)
{
    s_bus = bus;
}

bool SoftwareUpdate::serviceAvailable(dbus::Connection* connection)
{
    if (!connection)
        return false;
    dbus::Proxy daemon(connection, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus");
    // Running now, or startable: the service is D-Bus activated, so a machine with
    // mori-update installed answers "activatable" until somebody asks for it, and a
    // test's fake answers "running".
    for (const char* method : {"ListNames", "ListActivatableNames"}) {
        const dbus::Reply reply = daemon.call(method);
        if (reply.isError())
            continue;
        const auto names = reply.value<std::vector<std::string>>();
        if (names && std::find(names->begin(), names->end(), kService) != names->end())
            return true;
    }
    return false;
}

void SoftwareUpdate::reload()
{
    m_reload = m_service.getAllAsync([this](const dbus::Reply& reply) {
        if (const auto properties = reply.value<dbus::VariantMap>())
            apply(*properties);
        // A system that has never checked has no status file to show, so ask for
        // one now; reading the archive needs no permission.
        if (m_state == State::Unknown)
            check();
    });
}

void SoftwareUpdate::apply(const dbus::VariantMap& properties)
{
    auto text = [&properties](const char* name) {
        const auto it = properties.find(name);
        return it == properties.end() ? std::string() : it->second.value<std::string>();
    };
    auto number = [&properties](const char* name) {
        const auto it = properties.find(name);
        return it == properties.end() ? std::uint64_t(0) : std::uint64_t(it->second.value<std::uint32_t>());
    };
    auto flag = [&properties](const char* name) {
        const auto it = properties.find(name);
        return it != properties.end() && it->second.value<bool>();
    };

    if (properties.count("State"))
        m_state = stateFromName(text("State"));
    if (const auto it = properties.find("Pending"); it != properties.end()) {
        m_updates.clear();
        for (auto& [name, from, to, size] :
             it->second.value<std::vector<std::tuple<std::string, std::string, std::string, std::uint32_t>>>())
            m_updates.push_back({std::move(name), std::move(from), std::move(to), size});
    }
    // The same rows one field wider. Read after Pending because a service that
    // publishes both is answering one question, and the descriptions belong to the
    // packages in the list above, not to a second set.
    if (const auto it = properties.find("PendingDetails"); it != properties.end()) {
        m_details.clear();
        for (auto& [name, from, to, summary, security, note] :
             it->second.value<std::vector<std::tuple<std::string, std::string, std::string,
                                                     std::string, bool, std::string>>>())
            m_details.push_back({std::move(name), std::move(from), std::move(to),
                                 std::move(summary), security, std::move(note)});
    }
    if (const auto it = properties.find("SecurityCount"); it != properties.end())
        m_securityCount = int(it->second.value<std::int32_t>());
    if (const auto it = properties.find("Behind"); it != properties.end()) {
        m_ahead.clear();
        for (auto& [name, installed, archive] :
             it->second.value<std::vector<std::tuple<std::string, std::string, std::string>>>())
            m_ahead.push_back({std::move(name), std::move(installed), std::move(archive)});
    }
    if (const auto it = properties.find("Broken"); it != properties.end())
        m_broken = it->second.value<std::vector<std::string>>();
    if (properties.count("BrokenUnknown"))
        m_brokenReason = text("BrokenUnknown");
    if (const auto it = properties.find("Release"); it != properties.end())
        m_release = it->second.value<std::map<std::string, std::string>>();
    if (properties.count("Phase"))
        m_phase = text("Phase") == "installing" ? Phase::Installing : Phase::Downloading;
    if (const auto it = properties.find("Progress"); it != properties.end())
        m_progress = it->second.value<int32_t>();
    if (properties.count("CanCancel"))
        m_canCancel = flag("CanCancel");
    if (properties.count("Error")) {
        m_error = text("Error");
        // The service's own answer is the better explanation than the bus's.
        if (!m_error.empty())
            m_problem.clear();
    }
    // Anything the service says about the archive is worth showing even when the
    // person cannot install from it: who signed the index, and when it was read, is
    // the reason a refusal is or is not safe to override.
    if (properties.count("Bytes"))
        m_bytes = number("Bytes");
    if (properties.count("LastCheck"))
        m_lastCheck = text("LastCheck");
    if (properties.count("Archive"))
        m_archive = text("Archive");
    if (properties.count("Suite"))
        m_suite = text("Suite");
    if (properties.count("SuiteSource"))
        m_suiteSource = text("SuiteSource");
    if (properties.count("Channel"))
        m_channel = text("Channel");
    // The reasons an update is not possible, as the updater words them. Kept as a list because
    // each one is a separate thing a person can act on, and joining them here would decide what
    // reads as one sentence.
    if (const auto it = properties.find("Notes"); it != properties.end())
        m_notes = it->second.value<std::vector<std::string>>();
    if (properties.count("Architecture"))
        m_architecture = text("Architecture");
    if (properties.count("Fingerprint"))
        m_fingerprint = text("Fingerprint");
    if (properties.count("Signer"))
        m_signer = text("Signer");
    if (properties.count("KeyExpires"))
        m_keyExpires = text("KeyExpires");
    if (properties.count("IndexSha256"))
        m_indexSha256 = text("IndexSha256");
    if (properties.count("Product"))
        m_product = text("Product");
    if (properties.count("Version"))
        m_version = text("Version");
    if (properties.count("UpdaterVersion"))
        m_updaterVersion = text("UpdaterVersion");
    if (properties.count("Recovery"))
        m_recovery = text("Recovery");
    if (properties.count("Automatic"))
        m_automatic = flag("Automatic");
    if (const auto it = properties.find("History"); it != properties.end()) {
        m_history.clear();
        for (auto& [id, started, status, detail] :
             it->second.value<std::vector<std::tuple<std::string, std::string, std::string, std::string>>>())
            m_history.push_back({std::move(id), std::move(started), std::move(status), std::move(detail)});
    }
    if (properties.count("RestartNeeded"))
        m_restartNeeded = flag("RestartNeeded");
    changed.emit();
}

} // namespace settings
