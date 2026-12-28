// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/application_registry.h"
#include "base/desktop_entry.h"
#include "base/i18n.h"
#include "base/signal.h"
#include "pages/about/aboutinfo.h"
#include "pages/softwareupdate/softwareupdate.h"
#include "ui/button.h"
#include "ui/color_mixer.h"
#include "ui/dialog_window.h"
#include "ui/header_button.h"
#include "ui/icon.h"
#include "ui/label.h"
#include "ui/layout.h"
#include "ui/progress_bar.h"
#include "ui/theme.h"
#include "widgets/card.h"
#include "widgets/iconbutton.h"
#include "widgets/listrow.h"
#include "widgets/metrics.h"
#include "widgets/sections.h"
#include "window/page.h"
#include "window/pagelist.h"
#include "window/settingswindow.h"

using namespace cutefish;
using namespace cutefish::ui;
using cutefish::i18n::format;
using cutefish::i18n::tr;
using cutefish::i18n::trn;

namespace settings {

namespace {

// The icon of the application a package installs, when an entry is named
// after the package or names it as its icon or program; a package's icon
// otherwise.
static std::string packageIcon(const std::string& package)
{
    const base::ApplicationRegistry& registry = base::ApplicationRegistry::instance();
    if (const auto entry = registry.installedById(package); entry && !entry->icon.empty())
        return entry->icon;
    for (const auto& entry : registry.applications()) {
        if (entry->icon.empty())
            continue;
        const std::vector<std::string> command = base::DesktopEntry::parseExec(entry->exec);
        if (entry->icon == package
            || (!command.empty() && std::filesystem::path(command.front()).filename() == package))
            return entry->icon;
    }
    return "package-x-generic";
}

// The time the updater wrote, as it stands. It is a UTC instant from the status
// file, so it is shown as one rather than made to look like the wall clock here,
// which would be a guess about an offset nothing in the page knows.
static std::string readableTime(const std::string& instant)
{
    const std::size_t letter = instant.find('T');
    if (letter == std::string::npos || instant.size() < letter + 6)
        return instant;
    const std::string moment = instant.substr(0, letter) + ' ' + instant.substr(letter + 1, 5);
    const std::string offset = instant.substr(letter + 6);
    if (offset == "Z" || offset == "+00:00" || offset.rfind("+00:00", 0) == 0)
        return moment + " UTC";
    return instant;
}

static std::string byteSize(std::uint64_t size)
{
    return about::formatByteSize(double(size));
}

static constexpr double kStopButton = 24;
static constexpr double kStopGlyph = 16;
static constexpr double kCheckGlyph = 14;

// Keeps the stop button's place on the bar's line while the button hides, so
// the bar keeps its length.
class StopSlot : public View
{
public:
    StopSlot()
        : m_button(addChild<HeaderButton>(std::string(), kStopButton))
    {
    }

    HeaderButton* button() const { return m_button; }

    SizeF sizeHint() const override { return {kStopButton, kStopButton}; }

protected:
    void layout() override { m_button->setGeometry(localRect()); }

private:
    HeaderButton* m_button;
};

// Where the updates stand, with the one action that takes them further.
class StatusRow : public ListRow
{
public:
    StatusRow()
    {
        setInteractive(false);
        setMinimumRowHeight(metrics::twoLineRowHeight);
        ColumnLayout* texts = addContent<ColumnLayout>();
        texts->setSpacing(metrics::textSpacing);
        texts->setLayoutHints({.fillWidth = true, .verticalAlignment = Alignment::Center});
        m_title = texts->addChild<Label>();
        m_title->setName("softwareupdate:title");
        m_title->setElide(Label::Elide::Right);
        m_title->setLayoutHints({.fillWidth = true});
        m_progressRow = texts->addChild<RowLayout>();
        m_progressRow->setSpacing(metrics::controlSpacing);
        m_progressRow->setLayoutHints({.fillWidth = true});
        m_progress = m_progressRow->addChild<ProgressBar>();
        m_progress->setName("softwareupdate:progress");
        m_progress->setLayoutHints({.fillWidth = true, .alignment = Alignment::Center});
        StopSlot* slot = m_progressRow->addChild<StopSlot>();
        slot->setLayoutHints({.alignment = Alignment::Center});
        m_stop = slot->button();
        m_stop->setGlyph("stop", kStopGlyph);
        m_stop->setName("softwareupdate:stop");
        m_stop->setToolTip(tr("Stop"));
        m_detail = texts->addChild<SecondaryLabel>();
        m_detail->setName("softwareupdate:detail");
        m_detail->setWrap(true);
        m_detail->setLayoutHints({.fillWidth = true});
        m_busy = addContent<BusyIndicator>();
        m_busy->setLayoutHints({.preferredWidth = 18, .preferredHeight = 18});
        m_action = addContent<Button>();
        m_action->setName("softwareupdate:action");
    }

    Label* title() const { return m_title; }
    RowLayout* progressRow() const { return m_progressRow; }
    ProgressBar* progress() const { return m_progress; }
    HeaderButton* stop() const { return m_stop; }
    Label* detail() const { return m_detail; }
    BusyIndicator* busy() const { return m_busy; }
    Button* action() const { return m_action; }

protected:
    void layout() override
    {
        m_stop->setGlyphColor(Theme::current().disabledText);
        // The stop glyph, not its button, ends at the content edge, and the
        // button reaches past a line as tall as the title's, so the title
        // stays where it is over a second line of text.
        const double overhang = std::max(0.0, (kStopButton - m_title->sizeHint().height) / 2);
        m_progressRow->setPadding({.top = -overhang,
                                   .right = metrics::trailingGlyphMargin("stop", kStopGlyph,
                                                                         (kStopButton - kStopGlyph) / 2),
                                   .bottom = -overhang});
        ListRow::layout();
    }

private:
    Label* m_title;
    RowLayout* m_progressRow;
    ProgressBar* m_progress;
    HeaderButton* m_stop;
    Label* m_detail;
    BusyIndicator* m_busy;
    Button* m_action;
};

// One pending update: its name over the versions, and what it weighs.
class UpdateRow : public ListRow
{
public:
    explicit UpdateRow(const SoftwareUpdate::Update& update)
    {
        setInteractive(false);
        setMinimumRowHeight(metrics::twoLineRowHeight);
        ThemeIcon* icon = setLeading<ThemeIcon>(packageIcon(update.name), 24);
        icon->setName("softwareupdate:icon:" + update.name);
        ColumnLayout* texts = addContent<ColumnLayout>();
        texts->setSpacing(metrics::textSpacing);
        texts->setLayoutHints({.fillWidth = true, .verticalAlignment = Alignment::Center});
        Label* name = texts->addChild<Label>(update.name);
        name->setElide(Label::Elide::Right);
        name->setLayoutHints({.fillWidth = true});
        // "1.0.0 → 1.0.1", or the new version alone for a package nothing has yet.
        const std::string versions
                = update.from.empty() ? update.to : update.from + " \u2192 " + update.to;
        Label* change = texts->addChild<SecondaryLabel>(versions);
        change->setElide(Label::Elide::Middle);
        change->setLayoutHints({.fillWidth = true});
        Label* size = addContent<SecondaryLabel>(byteSize(update.size));
        size->setName("softwareupdate:size:" + update.name);
        size->setToolTip(versions);
    }
};

// One applied change, as the updater recorded it.
class HistoryRow : public ListRow
{
public:
    explicit HistoryRow(const SoftwareUpdate::Record& record)
    {
        setInteractive(false);
        setMinimumRowHeight(metrics::twoLineRowHeight);
        ColumnLayout* texts = addContent<ColumnLayout>();
        texts->setSpacing(metrics::textSpacing);
        texts->setLayoutHints({.fillWidth = true, .verticalAlignment = Alignment::Center});
        Label* when = texts->addChild<Label>(readableTime(record.started));
        when->setElide(Label::Elide::Right);
        when->setLayoutHints({.fillWidth = true});
        Label* detail = texts->addChild<SecondaryLabel>(
                record.detail.empty() ? record.id : record.detail + " \u00b7 " + record.id);
        detail->setElide(Label::Elide::Middle);
        detail->setLayoutHints({.fillWidth = true});
        addContent<SecondaryLabel>(record.status);
    }
};

class SoftwareUpdatePage : public Page
{
public:
    explicit SoftwareUpdatePage(SettingsWindow& window)
        : Page(window, tr("Software Update"))
    {
        Card* status = content()->addChild<Card>(Card::Style::List);
        status->setName("softwareupdate:status");
        m_status = status->addChild<StatusRow>();
        m_status->action()->onClicked = [this] { act(); };
        m_status->stop()->onClicked = [this] { m_update.cancel(); };

        m_list = content()->addChild<ColumnLayout>();
        m_list->setName("softwareupdate:list");
        m_list->setSpacing(metrics::sectionLabelSpacing);
        m_list->setLayoutHints({.fillWidth = true});
        RowLayout* header = m_list->addChild<RowLayout>();
        header->setSpacing(0);
        header->setLayoutHints({.fillWidth = true});
        SectionLabel* label = header->addChild<SectionLabel>(tr("Updates"));
        label->setMargins({metrics::cardHorizontalPadding, 0, metrics::s, 0});
        label->setLayoutHints({});
        m_check = header->addChild<IconButton>("refresh", kCheckGlyph);
        m_check->setName("softwareupdate:check");
        m_check->setColor(withAlpha(ColorId::Text, 0.85));
        m_check->setLayoutHints({.alignment = Alignment::Center});
        m_check->onClicked = [this] { m_update.check(); };
        header->addChild<View>()->setLayoutHints({.fillWidth = true});
        m_listCard = m_list->addChild<Card>(Card::Style::List);

        // Whether the updater's own timer looks at the archive every day. Turning
        // it off is the person's choice, and the service enables and disables the
        // timer it is asked about; the page keeps no second copy of that decision.
        m_daily = content()->addChild<Card>(Card::Style::List);
        m_daily->setName("softwareupdate:daily");
        m_automatic = m_daily->addChild<SwitchRow>(tr("Check for updates daily"));
        m_automatic->setName("softwareupdate:auto");
        m_automatic->onToggled = [this](bool enabled) { m_update.setAutomatic(enabled); };

        // What the offer came from, and who vouched for it: the point of Mori's
        // archive is that a person can check, so the page shows what it was
        // checked against rather than only the answer.
        m_archive = content()->addChild<ColumnLayout>();
        m_archive->setName("softwareupdate:archive");
        m_archive->setSpacing(metrics::sectionLabelSpacing);
        m_archive->setLayoutHints({.fillWidth = true});
        m_archive->addChild<SectionLabel>(tr("Updates archive"))
                ->setMargins({metrics::cardHorizontalPadding, 0, metrics::s, 0});
        Card* archiveCard = m_archive->addChild<Card>(Card::Style::List);
        m_system = archiveCard->addChild<InfoRow>(tr("System"));
        m_system->setName("softwareupdate:archive:system");
        m_release = archiveCard->addChild<InfoRow>(tr("Version"));
        m_release->setName("softwareupdate:archive:version");
        m_updater = archiveCard->addChild<InfoRow>(tr("Updater"));
        m_updater->setName("softwareupdate:archive:updater");
        m_uri = archiveCard->addChild<InfoRow>(tr("Address"));
        m_uri->setName("softwareupdate:archive:address");
        m_suite = archiveCard->addChild<InfoRow>(tr("Suite"));
        m_suite->setName("softwareupdate:archive:suite");
        m_architecture = archiveCard->addChild<InfoRow>(tr("Architecture"));
        m_architecture->setName("softwareupdate:archive:architecture");
        m_key = archiveCard->addChild<InfoRow>(tr("Signed by"));
        m_key->setName("softwareupdate:archive:key");
        m_expires = archiveCard->addChild<InfoRow>(tr("Key expires"));
        m_expires->setName("softwareupdate:archive:expires");
        m_checked = archiveCard->addChild<InfoRow>(tr("Last checked"));
        m_checked->setName("softwareupdate:archive:checked");
        m_index = archiveCard->addChild<InfoRow>(tr("Index"));
        m_index->setName("softwareupdate:archive:index");

        m_history = content()->addChild<ColumnLayout>();
        m_history->setName("softwareupdate:history");
        m_history->setSpacing(metrics::sectionLabelSpacing);
        m_history->setLayoutHints({.fillWidth = true});
        m_history->addChild<SectionLabel>(tr("History"))
                ->setMargins({metrics::cardHorizontalPadding, 0, metrics::s, 0});
        m_historyCard = m_history->addChild<Card>(Card::Style::List);

        // What a restart would come back to. Mori's layout is one root with the
        // previous kernel still in GRUB, so this is the recovery there is, in the
        // updater's own words; nothing here promises a way back to an earlier
        // system, because the installed system has none.
        m_recovery = content()->addChild<ColumnLayout>();
        m_recovery->setName("softwareupdate:recovery");
        m_recovery->setSpacing(metrics::sectionLabelSpacing);
        m_recovery->setLayoutHints({.fillWidth = true});
        m_recovery->addChild<SectionLabel>(tr("Recovery"))
                ->setMargins({metrics::cardHorizontalPadding, 0, metrics::s, 0});
        Card* recoveryCard = m_recovery->addChild<Card>(Card::Style::List);
        m_recoveryText = recoveryCard->addChild<ListRow>();
        m_recoveryText->setInteractive(false);
        m_recoveryText->setName("softwareupdate:recovery:text");
        m_recoveryBody = m_recoveryText->addContent<SecondaryLabel>();
        m_recoveryBody->setWrap(true);
        m_recoveryBody->setLayoutHints({.fillWidth = true});

        m_subscription = m_update.changed.connect([this] { update(); });
        // Application icons come once the registry has read the desktop entries.
        m_registry = base::ApplicationRegistry::instance().changed.connect([this] {
            m_shownUpdates.clear();
            update();
        });
        update();
    }

private:
    void act()
    {
        switch (m_update.state()) {
        case SoftwareUpdate::State::Available:
            m_update.update();
            break;
        case SoftwareUpdate::State::RestartSuggested:
            confirmRestart();
            break;
        default:
            m_update.check();
            break;
        }
    }

    void confirmRestart()
    {
        m_confirm = std::make_unique<ConfirmDialog>(
                &settingsWindow().window(), tr("Restart Now?"),
                tr("The applications close and the computer starts again, which finishes installing the updates. "
                   "Save your work first."));
        m_confirm->setCancelText(tr("Cancel"));
        // TRANSLATORS: the button that restarts the computer.
        m_confirm->setConfirmText(tr("Restart"));
        m_confirm->onAccepted = [this] { m_update.restart(); };
        m_confirm->show();
    }

    void update()
    {
        const SoftwareUpdate::State state = m_update.state();
        if (state == SoftwareUpdate::State::Checking || state == SoftwareUpdate::State::Updating)
            m_lastBusyState = state;
        const uint64_t count = m_update.updates().size();
        const int progress = m_update.progress();

        std::string title;
        std::string detail;
        std::string action;
        switch (state) {
        case SoftwareUpdate::State::Unknown:
        case SoftwareUpdate::State::Checking:
            title = tr("Checking for updates…");
            break;
        case SoftwareUpdate::State::UpToDate:
            title = tr("The system is up to date");
            action = tr("Check Now");
            break;
        case SoftwareUpdate::State::Available:
            title = trn("{n} update available", "{n} updates available", count);
            // TRANSLATORS: {size} is what the pending packages weigh, such as 16 MB.
            detail = m_update.bytes() > 0
                    ? format(tr("{size} to download. You can keep working while they install."),
                             {{"size", byteSize(m_update.bytes())}})
                    : std::string(tr("You can keep working while they install."));
            action = tr("Update Now");
            break;
        case SoftwareUpdate::State::Updating:
            if (m_update.phase() == SoftwareUpdate::Phase::Installing) {
                // TRANSLATORS: {percent} is how far the update has come, such as 80.
                title = progress >= 0 ? format(tr("Installing updates… {percent}%"),
                                               {{"percent", std::to_string(progress)}})
                                      : std::string(tr("Installing updates…"));
            } else {
                // TRANSLATORS: {percent} is how far the update has come, such as 42.
                title = progress >= 0 ? format(tr("Downloading updates… {percent}%"),
                                               {{"percent", std::to_string(progress)}})
                                      : std::string(tr("Downloading updates…"));
            }
            break;
        case SoftwareUpdate::State::RestartSuggested:
            title = tr("Updates installed");
            detail = tr("Restart the computer to finish installing them.");
            action = tr("Restart");
            break;
        case SoftwareUpdate::State::Error:
            title = m_lastBusyState == SoftwareUpdate::State::Updating ? tr("The updates could not be installed")
                                                                         : tr("Cannot check for updates");
            detail = m_update.error().empty() ? std::string(tr("Check the network connection and try again."))
                                              : m_update.error();
            action = tr("Check Now");
            break;
        }
        // A command the bus refused is the newest thing the page knows, and the
        // reason matters: "not authorized" is a person, not a broken download.
        if (!m_update.problem().empty())
            detail = m_update.problem();

        m_status->title()->setText(title);
        m_status->detail()->setText(detail);
        m_status->detail()->setVisible(!detail.empty());
        m_status->progressRow()->setVisible(state == SoftwareUpdate::State::Updating);
        m_status->progress()->setIndeterminate(progress < 0);
        m_status->progress()->setValue(std::max(0, progress) / 100.0);
        m_status->stop()->setVisible(m_update.canCancel());
        m_status->busy()->setVisible(state == SoftwareUpdate::State::Unknown
                                     || state == SoftwareUpdate::State::Checking);
        m_status->action()->setText(action);
        m_status->action()->setVisible(!action.empty());

        const bool listed = state == SoftwareUpdate::State::Available || state == SoftwareUpdate::State::Updating;
        m_list->setVisible(listed && count > 0);
        m_check->setVisible(state == SoftwareUpdate::State::Available);
        if (m_update.updates() != m_shownUpdates) {
            m_shownUpdates = m_update.updates();
            for (ListRow* row : m_rows)
                m_listCard->takeChild(row);
            m_rows.clear();
            for (const SoftwareUpdate::Update& update : m_shownUpdates)
                m_rows.push_back(m_listCard->addChild<UpdateRow>(update));
        }

        m_automatic->setChecked(m_update.automatic());

        m_system->setValue(m_update.product());
        m_release->setValue(m_update.version());
        m_updater->setValue(m_update.updaterVersion());
        m_uri->setValue(m_update.archive());
        m_suite->setValue(m_update.suite());
        m_architecture->setValue(m_update.architecture());
        // The fingerprint is what a person compares against docs/APT-KEY-CUSTODY.md;
        // the short id is what a keyring listing shows, so both are on the line.
        std::string key = m_update.fingerprint();
        if (!m_update.signer().empty() && !key.empty() && key != m_update.signer())
            key = key + " (" + m_update.signer() + ")";
        m_key->setValue(key);
        m_expires->setValue(readableTime(m_update.keyExpires()));
        m_checked->setValue(readableTime(m_update.lastCheck()));
        // TRANSLATORS: a SHA-256 is spelled out after the word for what it hashes.
        m_index->setValue(m_update.indexSha256().empty()
                          ? std::string()
                          : format(tr("SHA-256 {hash}"), {{"hash", m_update.indexSha256()}}));
        const bool knowsArchive = !m_update.archive().empty() || !m_update.fingerprint().empty();
        m_archive->setVisible(knowsArchive);

        if (m_update.history() != m_shownHistory) {
            m_shownHistory = m_update.history();
            for (ListRow* row : m_historyRows)
                m_historyCard->takeChild(row);
            m_historyRows.clear();
            for (const SoftwareUpdate::Record& record : m_shownHistory) {
                HistoryRow* row = m_historyCard->addChild<HistoryRow>(record);
                row->setName("softwareupdate:history:" + record.id);
                m_historyRows.push_back(row);
            }
        }
        m_history->setVisible(!m_shownHistory.empty());

        m_recoveryBody->setText(m_update.recovery());
        m_recovery->setVisible(!m_update.recovery().empty());
    }

    SoftwareUpdate m_update;
    base::Subscription m_subscription;
    base::Subscription m_registry;
    SoftwareUpdate::State m_lastBusyState = SoftwareUpdate::State::Checking;
    std::vector<SoftwareUpdate::Update> m_shownUpdates;
    std::vector<SoftwareUpdate::Record> m_shownHistory;

    StatusRow* m_status;
    ColumnLayout* m_list;
    IconButton* m_check;
    Card* m_listCard;
    std::vector<ListRow*> m_rows;
    Card* m_daily;
    SwitchRow* m_automatic;
    ColumnLayout* m_archive;
    InfoRow* m_system;
    InfoRow* m_release;
    InfoRow* m_updater;
    InfoRow* m_uri;
    InfoRow* m_suite;
    InfoRow* m_architecture;
    InfoRow* m_key;
    InfoRow* m_expires;
    InfoRow* m_checked;
    InfoRow* m_index;
    ColumnLayout* m_history;
    Card* m_historyCard;
    std::vector<ListRow*> m_historyRows;
    ColumnLayout* m_recovery;
    ListRow* m_recoveryText;
    SecondaryLabel* m_recoveryBody;
    std::unique_ptr<ConfirmDialog> m_confirm;
};

// The page is there while the updater's service is on the system bus, or can be
// started from it.
class MoriServicesWatch : public AvailabilityWatch
{
public:
    explicit MoriServicesWatch(AvailabilityCallback callback)
        : m_callback(std::move(callback))
    {
        base::dbus::Connection* bus = SoftwareUpdate::bus();
        if (!bus) {
            m_callback(false);
            return;
        }
        m_available = SoftwareUpdate::serviceAvailable(bus);
        m_callback(m_available);
        // Activation is what makes a machine that has mori-update installed answer,
        // and a service that died stops answering.
        m_watch = bus->watchName("org.mori.Services", [this](const std::string& owner) {
            const bool now = !owner.empty() || SoftwareUpdate::serviceAvailable(SoftwareUpdate::bus());
            if (now == m_available)
                return;
            m_available = now;
            m_callback(now);
        });
    }

private:
    AvailabilityCallback m_callback;
    base::dbus::NameWatch m_watch;
    bool m_available = false;
};

} // namespace

static const PageRegistration registration(
        "softwareupdate",
        [](SettingsWindow& window) -> std::unique_ptr<Page> { return std::make_unique<SoftwareUpdatePage>(window); },
        [](SettingsWindow&, AvailabilityCallback callback) -> std::unique_ptr<AvailabilityWatch> {
            return std::make_unique<MoriServicesWatch>(std::move(callback));
        });

} // namespace settings
