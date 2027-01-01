// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "base/dbus.h"
#include "base/signal.h"

namespace settings {

// mori-update's org.mori.Services.SoftwareUpdate on the system bus: what the
// updater read from the archive Mori signs, and the commands that make it work.
// Read asynchronously and kept up to date, so the getters never block.
class SoftwareUpdate
{
public:
    enum class State {
        Unknown,
        Checking,
        UpToDate,
        Available,
        Updating,
        // Installed in this boot; a restart finishes them.
        RestartSuggested,
        // An update is there and something is stopping this machine from taking it: not enough
        // free space, an index naming a channel this machine does not follow, a package dpkg
        // left half-configured. mori-update's exit status 2, which is not a failure to diagnose
        // and not the same sentence as Error.
        Blocked,
        Error,
    };

    enum class Phase {
        Downloading,
        Installing,
    };

    // One package the archive offers: the version installed, the version
    // offered, and how many bytes that costs.
    struct Update
    {
        std::string name;
        std::string from;
        std::string to;
        std::uint64_t size = 0;

        bool operator==(const Update&) const = default;
    };

    // The same package with what a person reads next to its name: the archive's
    // one-line description, and whether Mori labelled this update a security fix.
    // It is a separate shape because Pending keeps its four fields for a client
    // built against Mori 1.1, which cannot read a wider tuple; a service that old
    // publishes no PendingDetails at all and these stay empty.
    struct Detail
    {
        std::string name;
        std::string from;
        std::string to;
        std::string summary;
        bool security = false;
        std::string securityNote;

        bool operator==(const Detail&) const = default;
    };

    // A package this system has a newer version of than the archive does. Mori does
    // not downgrade, so this is not an update; it is shown because a pending count
    // of zero otherwise reads as an archive with nothing in it, when what it means
    // is an archive behind the machine looking at it.
    struct Ahead
    {
        std::string name;
        std::string installed;
        std::string archive;

        bool operator==(const Ahead&) const = default;
    };

    // One line of the updater's history: what it did, when, and how it ended.
    struct Record
    {
        std::string id;
        std::string started;
        std::string status;
        std::string detail;

        bool operator==(const Record&) const = default;
    };

    SoftwareUpdate();

    State state() const { return m_state; }
    const std::vector<Update>& updates() const { return m_updates; }
    // Pending with descriptions and security flags, empty against a service that
    // predates them; the page falls back to updates() rather than showing nothing.
    const std::vector<Detail>& details() const { return m_details; }
    // How many of the pending set Mori labelled a security fix, as the signed index
    // said - not a guess from the package name.
    int securityCount() const { return m_securityCount; }
    const std::vector<Ahead>& ahead() const { return m_ahead; }
    // Packages dpkg left half-configured, or the reason dpkg would not answer. The
    // updater refuses to install over these, and the page says so before a person
    // clicks Install and watches it refuse.
    const std::vector<std::string>& broken() const { return m_broken; }
    const std::string& brokenReason() const { return m_brokenReason; }
    // What the signed index named this release: version, name, channel, notes URL,
    // date, and the archive's own Origin, Label, Suite and Codename. Empty when the
    // archive predates Mori's release fields or was never read.
    const std::map<std::string, std::string>& release() const { return m_release; }
    std::string releaseField(const char* key) const;
    // The release this machine could have, and where its notes are. The notes URL is
    // only returned when the updater kept it, which is only when it is an https link
    // to Mori's own release pages; nothing here follows a link the index invented.
    std::string releaseVersion() const { return releaseField("version"); }
    std::string releaseName() const { return releaseField("name"); }
    std::string releaseChannel() const { return releaseField("channel"); }
    std::string releaseDate() const { return releaseField("date"); }
    // Checked again here, not only in the updater: the page is the thing that hands
    // the URL to a browser, and a link from a signed index is still a link.
    std::string releaseNotes() const;

    // While updating.
    Phase phase() const { return m_phase; }
    // While updating: from 0 to 100, -1 while unknown.
    int progress() const { return m_progress; }
    // While updating: whether cancel() can still stop it.
    bool canCancel() const { return m_canCancel; }
    // In the Error state: the updater's text, which may be empty.
    const std::string& error() const { return m_error; }
    // Why the last command was refused, when the service refused it rather than
    // failing: "not authorized" comes back over the bus, not in Error.
    const std::string& problem() const { return m_problem; }

    // The pending set, and its size; what is on offer and who vouched for it.
    std::uint64_t bytes() const { return m_bytes; }
    const std::string& archive() const { return m_archive; }
    const std::string& suite() const { return m_suite; }
    // How the updater knows that suite: "apt" when it read it off this machine's own apt
    // sources, "config" when something named it on purpose, "default" when nothing here
    // names a Mori archive at all. The third answer is the one that used to be shown as
    // though it were the machine's own choice, on machines that had moved channel.
    const std::string& suiteSource() const { return m_suiteSource; }
    // Which channel this machine follows, as the updater states it - derived from the suite in
    // the apt source, which is the fact, rather than from a setting that could drift from it.
    // The index's own claim is releaseField("channel"); the two disagreeing is the refusal, so
    // both are kept apart rather than one overwriting the other.
    const std::string& channel() const { return m_channel; }
    // Why an update cannot be installed right now, in the updater's words. Empty when nothing
    // is refusing. These are the sentences a person acts on - free space, a wrong suite - so
    // they are shown, not logged.
    const std::vector<std::string>& notes() const { return m_notes; }
    const std::string& architecture() const { return m_architecture; }
    const std::string& fingerprint() const { return m_fingerprint; }
    const std::string& signer() const { return m_signer; }
    const std::string& keyExpires() const { return m_keyExpires; }
    const std::string& indexSha256() const { return m_indexSha256; }
    const std::string& lastCheck() const { return m_lastCheck; }
    // What this machine says it is, and which updater is installed to change it.
    const std::string& product() const { return m_product; }
    const std::string& version() const { return m_version; }
    const std::string& updaterVersion() const { return m_updaterVersion; }
    const std::vector<Record>& history() const { return m_history; }
    // Whether an applied update is waiting for a restart, in the updater's own words.
    bool restartNeeded() const { return m_restartNeeded; }
    // The recovery the installed layout offers, as "mori-update boot" reported it.
    const std::string& recovery() const { return m_recovery; }
    // Whether the daily check timer is on.
    bool automatic() const { return m_automatic; }

    // Asks the service to read its files again; it pushes what it found.
    void refresh();
    void check();
    void update();
    void cancel();
    void restart();
    void setAutomatic(bool enabled);

    // Where the page looks for the updater's service: the system bus, unless a
    // test put its own.
    static cutefish::base::dbus::Connection* bus();
    static void setBus(cutefish::base::dbus::Connection* bus);
    // Whether that bus has the service now or could start it. A page offered
    // without this would sit on a machine that ships no updater.
    static bool serviceAvailable(cutefish::base::dbus::Connection* bus);

    cutefish::base::Signal<> changed;

private:
    void reload();
    void apply(const cutefish::base::dbus::VariantMap& properties);
    void command(const std::string& method);
    void refused(const cutefish::base::dbus::Reply& reply, const char* what);

    cutefish::base::dbus::Proxy m_service;
    cutefish::base::dbus::NameWatch m_watch;
    cutefish::base::dbus::Match m_changedMatch;
    cutefish::base::dbus::PendingCall m_reload;
    // The command last asked for, kept so its reply still has somewhere to
    // arrive: a dropped PendingCall unregisters the callback with it.
    cutefish::base::dbus::PendingCall m_command;
    State m_state = State::Unknown;
    std::vector<Update> m_updates;
    std::vector<Detail> m_details;
    int m_securityCount = 0;
    std::vector<Ahead> m_ahead;
    std::vector<std::string> m_broken;
    std::string m_brokenReason;
    std::map<std::string, std::string> m_release;
    Phase m_phase = Phase::Downloading;
    int m_progress = -1;
    bool m_canCancel = false;
    std::string m_error;
    std::string m_problem;
    std::uint64_t m_bytes = 0;
    std::string m_archive;
    std::string m_suite;
    std::string m_suiteSource;
    std::string m_channel;
    std::vector<std::string> m_notes;
    std::string m_architecture;
    std::string m_fingerprint;
    std::string m_signer;
    std::string m_keyExpires;
    std::string m_indexSha256;
    std::string m_lastCheck;
    std::string m_product;
    std::string m_version;
    std::string m_updaterVersion;
    std::vector<Record> m_history;
    bool m_restartNeeded = false;
    std::string m_recovery;
    bool m_automatic = false;
};

} // namespace settings
