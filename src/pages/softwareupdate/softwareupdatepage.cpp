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
#include "base/mime_apps.h"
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
#include "ui/switch.h"
#include "ui/theme.h"
#include "ui/window.h"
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
    // What follows "HH:MM" is the seconds and then the zone; mori-update writes
    // "2026-12-28T02:00:00Z" and, on the D-Bus, the offset form. Skipping the
    // seconds rather than the clock is the difference between reading "Z" and
    // reading ":00Z".
    std::string offset = instant.substr(letter + 6);
    if (offset.size() >= 3 && offset.front() == ':')
        offset = offset.substr(3);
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

// One pending update: its name over the versions and what it weighs, a line saying so when
// Mori's signed index labelled it a security fix, and the archive's description of it once
// Details are open. "2 updates available" is not the sentence that makes a person install now
// - the one that does is which of them closes a hole - and that answer comes from the index,
// never from a guess at the package name.
class UpdateRow : public ListRow
{
public:
    UpdateRow(const SoftwareUpdate::Detail& detail, std::uint64_t size, bool expanded)
    {
        setInteractive(false);
        setMinimumRowHeight(metrics::twoLineRowHeight);
        ThemeIcon* icon = setLeading<ThemeIcon>(packageIcon(detail.name), 24);
        icon->setName("softwareupdate:icon:" + detail.name);
        ColumnLayout* texts = addContent<ColumnLayout>();
        texts->setSpacing(metrics::textSpacing);
        texts->setLayoutHints({.fillWidth = true, .verticalAlignment = Alignment::Center});
        Label* name = texts->addChild<Label>(detail.name);
        name->setName("softwareupdate:name:" + detail.name);
        name->setElide(Label::Elide::Right);
        name->setLayoutHints({.fillWidth = true});
        // "1.0.0 → 1.0.1", or the new version alone for a package nothing has yet.
        const std::string versions
                = detail.from.empty() ? detail.to : detail.from + " \u2192 " + detail.to;
        Label* change = texts->addChild<SecondaryLabel>(versions);
        change->setName("softwareupdate:versions:" + detail.name);
        change->setElide(Label::Elide::Middle);
        change->setLayoutHints({.fillWidth = true});
        if (detail.security) {
            // The index's own note when it carries one, so the row names what it fixes.
            Label* badge = texts->addChild<SecondaryLabel>(
                    detail.securityNote.empty() ? std::string(tr("Security update"))
                                                : format(tr("Security update \u00b7 {note}"),
                                                         {{"note", detail.securityNote}}));
            badge->setName("softwareupdate:security:" + detail.name);
            badge->setElide(Label::Elide::Middle);
            badge->setLayoutHints({.fillWidth = true});
        }
        if (expanded && !detail.summary.empty()) {
            // The archive's own first Description line, whole. Out of the way until asked
            // for, because a paragraph per package is not what anybody reads on the way to
            // pressing Install, and a name with no description beside it is a name.
            Label* summary = texts->addChild<SecondaryLabel>(detail.summary);
            summary->setName("softwareupdate:summary:" + detail.name);
            summary->setElide(Label::Elide::None);
            summary->setWrap(true);
            summary->setLayoutHints({.fillWidth = true});
        }
        Label* bytes = addContent<SecondaryLabel>(byteSize(size));
        bytes->setName("softwareupdate:size:" + detail.name);
        bytes->setToolTip(versions);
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

// A package whose installed version is ahead of the archive's. It is not an update and
// mori-update will not touch it, because Mori does not downgrade; it is listed because a
// pending count of zero otherwise reads as an empty archive, when what it means is an
// archive behind the machine looking at it - a pre-release or hand-built package, or a
// system restored from a newer image.
class BehindRow : public ListRow
{
public:
    explicit BehindRow(const SoftwareUpdate::Ahead& ahead)
    {
        setInteractive(false);
        setMinimumRowHeight(metrics::twoLineRowHeight);
        // The row is named, not its first line: a package being left alone is one fact -
        // which package, what is installed, what the archive has - and a reader of the row
        // should not have to know which of its two lines carries which half of it.
        setName("softwareupdate:behind:" + ahead.name);
        ColumnLayout* texts = addContent<ColumnLayout>();
        texts->setSpacing(metrics::textSpacing);
        texts->setLayoutHints({.fillWidth = true, .verticalAlignment = Alignment::Center});
        Label* name = texts->addChild<Label>(ahead.name);
        name->setElide(Label::Elide::Right);
        name->setLayoutHints({.fillWidth = true});
        // TRANSLATORS: {installed} is the version this machine has, {archive} the older
        // one the archive offers.
        Label* versions = texts->addChild<SecondaryLabel>(
                format(tr("{installed} installed \u00b7 {archive} in the archive"),
                       {{"installed", ahead.installed}, {"archive", ahead.archive}}));
        versions->setElide(Label::Elide::Middle);
        versions->setLayoutHints({.fillWidth = true});
    }
};

// The pending set as this page draws it: PendingDetails where the service publishes
// them, the narrower Pending rows where it does not, and the byte count from whichever of
// the two carries it. An updater built for Mori 1.1 has no descriptions to give, and a
// page that insisted on them would show an empty list on exactly the old systems that are
// about to upgrade through it.
struct PendingRow
{
    SoftwareUpdate::Detail detail;
    std::uint64_t size = 0;

    bool operator==(const PendingRow&) const = default;
};

static std::vector<PendingRow> pendingRows(const SoftwareUpdate& update)
{
    std::vector<PendingRow> rows;
    rows.reserve(update.updates().size());
    for (const SoftwareUpdate::Update& one : update.updates()) {
        PendingRow row;
        row.detail = {one.name, one.from, one.to, {}, false, {}};
        row.size = one.size;
        for (const SoftwareUpdate::Detail& detail : update.details()) {
            if (detail.name == one.name) {
                // The description and the flag, keeping the weight from Pending.
                row.detail = detail;
                break;
            }
        }
        rows.push_back(std::move(row));
    }
    // A detail Pending did not name is still a package the service listed as pending, so
    // it gets its line with no weight rather than being left off the page.
    for (const SoftwareUpdate::Detail& detail : update.details()) {
        if (std::none_of(rows.begin(), rows.end(),
                         [&detail](const PendingRow& row) { return row.detail.name == detail.name; }))
            rows.push_back({detail, 0});
    }
    return rows;
}

// The sentence the status line adds when the package system is not in a state to be written
// to. The two cases are different problems with different fixes - names to repair, or a dpkg
// that would not answer - so they are not collapsed into one warning.
static std::string needsAttentionReason(const SoftwareUpdate& update)
{
    if (!update.broken().empty())
        // TRANSLATORS: {n} packages are half-installed, so the updater will refuse to install
        // anything until they are repaired.
        return trn("{n} package is not fully installed, so updates will not install until it is repaired",
                   "{n} packages are not fully installed, so updates will not install until they are repaired",
                   uint64_t(update.broken().size()));
    return tr("Updates will not install until the package system can be checked.");
}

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

        // What the signed index names this release. The updater read it out of the
        // Release file Mori's own key signed, so the version offered here is not a number
        // compiled into the application and a stale archive cannot be mistaken for a new
        // one. An index published before Mori stamped a release into it has nothing to
        // say, and the section says that instead of showing blank lines.
        m_releaseSection = content()->addChild<ColumnLayout>();
        m_releaseSection->setName("softwareupdate:release");
        m_releaseSection->setSpacing(metrics::sectionLabelSpacing);
        m_releaseSection->setLayoutHints({.fillWidth = true});
        m_releaseSection->addChild<SectionLabel>(tr("Release"))
                ->setMargins({metrics::cardHorizontalPadding, 0, metrics::s, 0});
        Card* releaseCard = m_releaseSection->addChild<Card>(Card::Style::List);
        m_available = releaseCard->addChild<InfoRow>(tr("Available version"));
        m_available->setName("softwareupdate:release:available");
        m_availableRow = releaseCard->addChild<InfoRow>(tr("Release name"));
        m_availableRow->setName("softwareupdate:release:name");
        m_channel = releaseCard->addChild<InfoRow>(tr("Channel"));
        m_channel->setName("softwareupdate:release:channel");
        m_released = releaseCard->addChild<InfoRow>(tr("Released"));
        m_released->setName("softwareupdate:release:released");
        m_notesUrl = releaseCard->addChild<InfoRow>(tr("Release notes"));
        m_notesUrl->setName("softwareupdate:release:notes");
        // A Button is not a value, so it gets a row of its own rather than an InfoRow
        // that would hide itself whenever the value is empty and the action is not.
        m_notesRow = releaseCard->addChild<ListRow>();
        m_notesRow->setInteractive(false);
        m_notesRow->setName("softwareupdate:release:notes-row");
        m_notesRow->addContent<View>()->setLayoutHints({.fillWidth = true});
        m_openNotes = m_notesRow->addContent<Button>();
        m_openNotes->setName("softwareupdate:release:notes-button");
        m_openNotes->setText(tr("View Release Notes"));
        m_openNotes->onClicked = [this] { openNotes(); };
        // Where the notes went when nothing on this machine opens web links. The address is
        // already a line of its own above, so this says what happened rather than repeating
        // the thing to click; Settings neither fetches nor renders the notes itself.
        m_notesProblem = releaseCard->addChild<ListRow>();
        m_notesProblem->setInteractive(false);
        m_notesProblem->setName("softwareupdate:release:notes-problem");
        m_notesProblemBody = m_notesProblem->addContent<SecondaryLabel>();
        m_notesProblemBody->setWrap(true);
        m_notesProblemBody->setLayoutHints({.fillWidth = true});
        m_notesProblem->setVisible(false);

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
        // "View Details" is the difference between a list of names and a list of
        // packages: it puts the archive's description of each one under its versions, and
        // says what a flagged update fixes. Out of the way until asked for, because a
        // paragraph per package is not what anybody reads on the way to pressing Install.
        m_details = header->addChild<Button>();
        m_details->setName("softwareupdate:details");
        m_details->setText(tr("View Details"));
        m_details->setLayoutHints({.alignment = Alignment::Center});
        m_details->onClicked = [this] {
            m_showDetails = !m_showDetails;
            // The rows change shape, so they are rebuilt rather than relabelled.
            update();
        };
        header->addChild<View>()->setLayoutHints({.preferredWidth = metrics::s});
        m_listCard = m_list->addChild<Card>(Card::Style::List);

        // Whether the updater's own timer looks at the archive every day. Turning
        // it off is the person's choice, and the service enables and disables the
        // timer it is asked about; the page keeps no second copy of that decision.
        m_daily = content()->addChild<Card>(Card::Style::List);
        m_daily->setName("softwareupdate:daily");
        m_automatic = m_daily->addChild<SwitchRow>(tr("Check for updates daily"));
        m_automatic->setName("softwareupdate:auto");
        // The row does not react to clicks, so what a click has to land on is the switch
        // itself - named the way every other switch row in Settings names its control.
        m_automatic->control()->setName("softwareupdate:autoSwitch");
        m_automatic->onToggled = [this](bool enabled) { m_update.setAutomatic(enabled); };

        // Packages dpkg says are not fully installed. This is the state in which an
        // install makes things worse rather than better, so mori-update refuses to run
        // one until it is cleared, and the page says the same thing before the button is
        // pressed rather than letting the refusal arrive as a surprise. When dpkg would
        // not answer at all, that reason is shown: an updater that could not look is not
        // an updater that found nothing, and the difference is the whole message.
        m_brokenSection = content()->addChild<ColumnLayout>();
        m_brokenSection->setName("softwareupdate:broken");
        m_brokenSection->setSpacing(metrics::sectionLabelSpacing);
        m_brokenSection->setLayoutHints({.fillWidth = true});
        m_brokenSection->addChild<SectionLabel>(tr("Needs attention"))
                ->setMargins({metrics::cardHorizontalPadding, 0, metrics::s, 0});
        Card* brokenCard = m_brokenSection->addChild<Card>(Card::Style::List);
        m_brokenWhy = brokenCard->addChild<ListRow>();
        m_brokenWhy->setInteractive(false);
        m_brokenWhy->setName("softwareupdate:broken:why");
        m_brokenWhyBody = m_brokenWhy->addContent<SecondaryLabel>();
        m_brokenWhyBody->setWrap(true);
        m_brokenWhyBody->setLayoutHints({.fillWidth = true});
        m_brokenCard = brokenCard;

        // Installed ahead of the archive, so deliberately not offered.
        m_behindSection = content()->addChild<ColumnLayout>();
        m_behindSection->setName("softwareupdate:behind");
        m_behindSection->setSpacing(metrics::sectionLabelSpacing);
        m_behindSection->setLayoutHints({.fillWidth = true});
        m_behindSection->addChild<SectionLabel>(tr("Not offered"))
                ->setMargins({metrics::cardHorizontalPadding, 0, metrics::s, 0});
        m_behindCard = m_behindSection->addChild<Card>(Card::Style::List);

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
        // "Installed version", because the release section above names a version that is not
        // this one and the two must not read as the same number.
        m_release = archiveCard->addChild<InfoRow>(tr("Installed version"));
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
            m_shownRows.clear();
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

    // Hands the notes to whatever this desktop has for https links. Settings neither fetches
    // nor renders them: the address has already been allowlisted to Mori's own release pages
    // by SoftwareUpdate::releaseNotes(), and a browser is the application that shows a web
    // page. A signed index naming some other address gets a sentence, not a click.
    void openNotes()
    {
        const std::string url = m_update.releaseNotes();
        if (url.empty()) {
            reportNotes(tr("The archive did not name release notes."));
            return;
        }
        const auto show = [this, alive = std::weak_ptr<int>(m_alive)](std::string text) {
            if (!alive.lock())
                return;
            reportNotes(text);
        };
        const auto open = [url, show](const std::string& token) {
            base::mimeapps::openUri(url, token, [url, show](bool started) {
                if (started)
                    return;
                // TRANSLATORS: {url} is the release notes address, which nothing on this
                // machine would open.
                show(format(tr("Nothing here opens web links. Open {url} in a browser."), {{"url", url}}));
            });
        };
        if (window())
            window()->requestActivationToken(open);
        else
            open({});
    }

    void reportNotes(std::string text)
    {
        m_notesProblemBody->setText(text);
        m_notesProblem->setVisible(!text.empty());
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
        case SoftwareUpdate::State::Available: {
            title = trn("{n} update available", "{n} updates available", count);
            // TRANSLATORS: {size} is what the pending packages weigh, such as 16 MB.
            detail = m_update.bytes() > 0
                    ? format(tr("{size} to download. You can keep working while they install."),
                             {{"size", byteSize(m_update.bytes())}})
                    : std::string(tr("You can keep working while they install."));
            // The count that makes a person install now, not the next one that is
            // convenient: how many of these close a security problem. It comes from Mori's
            // signed index, not from a guess at package names, so it cannot be invented by a
            // package called "openssl-fix-me".
            if (m_update.securityCount() > 0) {
                // TRANSLATORS: {n} is how many of the pending updates the signed archive
                // labelled security fixes.
                const std::string security = trn("{n} of them fixes a security problem",
                                                 "{n} of them fix security problems",
                                                 uint64_t(m_update.securityCount()));
                detail = detail.empty() ? security : detail + " " + security;
            }
            action = tr("Update Now");
            break;
        }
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
        // What the archive offers as a release, read out of the Release file Mori's own key
        // signed. Shown only when the updater found a release to read: an archive published
        // before Mori stamped release identity into it has nothing to say, and blank lines
        // would read as a release with no version rather than as an index that was never
        // labelled.
        const bool knowsRelease = !m_update.release().empty();
        m_releaseSection->setVisible(knowsRelease);
        m_available->setValue(m_update.releaseVersion());
        m_availableRow->setValue(m_update.releaseName());
        m_channel->setValue(m_update.releaseChannel());
        m_released->setValue(readableTime(m_update.releaseDate()));
        // The link is offered only when the updater kept it, which is only when it is an
        // https address on Mori's own release pages.
        const std::string notes = m_update.releaseNotes();
        m_notesUrl->setValue(notes);
        m_notesRow->setVisible(!notes.empty());
        if (notes != m_shownNotes) {
            m_shownNotes = notes;
            m_notesProblemBody->setText({});
            m_notesProblem->setVisible(false);
        }
        // A rejected link is said out loud rather than dropped, because the archive did name
        // notes and the person is owed the difference between "no notes" and "notes Mori will
        // not open a link to".
        const std::string rejected = m_update.releaseField("notes_rejected");
        if (!rejected.empty() && m_notesProblemBody->text().empty()) {
            m_notesProblemBody->setText(
                    // TRANSLATORS: {url} is the address the archive named, which is outside
                    // Mori's own release pages and so will not be opened from here.
                    format(tr("The archive named release notes at {url}, which is not a Mori "
                              "release page, so they are not offered here."),
                           {{"url", rejected}}));
            m_notesProblem->setVisible(true);
        }

        // Packages dpkg left half-configured. Installing over them is how a recoverable
        // problem becomes an unrecoverable one, so the updater refuses and the page says so
        // in the status line as well as in its own section, where the names are.
        const bool needsAttention = !m_update.broken().empty() || !m_update.brokenReason().empty();
        m_brokenSection->setVisible(needsAttention);
        m_brokenWhy->setVisible(!m_update.brokenReason().empty());
        m_brokenWhyBody->setText(m_update.brokenReason());
        if (m_update.broken() != m_shownBroken) {
            m_shownBroken = m_update.broken();
            for (ListRow* row : m_brokenRows)
                m_brokenCard->takeChild(row);
            m_brokenRows.clear();
            for (const std::string& name : m_shownBroken) {
                ListRow* row = m_brokenCard->addChild<ListRow>(name);
                row->setInteractive(false);
                row->setName("softwareupdate:broken:" + name);
                m_brokenRows.push_back(row);
            }
        }
        if (needsAttention && !title.empty() && m_update.problem().empty())
            detail = detail.empty()
                    ? std::string(needsAttentionReason(m_update))
                    : detail + " " + needsAttentionReason(m_update);

        // Installed ahead of the archive: no update is offered for these and none will be,
        // because Mori does not downgrade. Listed so a pending count of zero is not mistaken
        // for an archive with nothing in it.
        const bool knowsBehind = !m_update.ahead().empty();
        m_behindSection->setVisible(knowsBehind);
        if (m_update.ahead() != m_shownAhead) {
            m_shownAhead = m_update.ahead();
            for (ListRow* row : m_behindRows)
                m_behindCard->takeChild(row);
            m_behindRows.clear();
            for (const SoftwareUpdate::Ahead& ahead : m_shownAhead)
                m_behindRows.push_back(m_behindCard->addChild<BehindRow>(ahead));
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
        m_details->setVisible(state == SoftwareUpdate::State::Available);
        m_details->setText(m_showDetails ? tr("Hide Details") : tr("View Details"));
        const std::vector<PendingRow> rows = pendingRows(m_update);
        if (rows != m_shownRows || m_showDetails != m_shownDetailsState) {
            m_shownRows = rows;
            m_shownDetailsState = m_showDetails;
            for (ListRow* row : m_rows)
                m_listCard->takeChild(row);
            m_rows.clear();
            for (const PendingRow& row : m_shownRows)
                m_rows.push_back(m_listCard->addChild<UpdateRow>(row.detail, row.size, m_showDetails));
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
        // Hidden with no value, which InfoRow already does; the section is what tells the
        // person there is nothing to hide when the archive itself is unknown.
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
    // What is on the page already, so that a push from the service rebuilds only the
    // sections whose data actually moved.
    std::vector<PendingRow> m_shownRows;
    bool m_shownDetailsState = false;
    std::vector<std::string> m_shownBroken;
    std::vector<SoftwareUpdate::Ahead> m_shownAhead;
    std::string m_shownNotes;
    std::vector<SoftwareUpdate::Record> m_shownHistory;
    // Kept so a reply that arrives after the page went away - the registry still reading,
    // the runtime taking its time - finds nothing to talk to.
    std::shared_ptr<int> m_alive = std::make_shared<int>(0);

    StatusRow* m_status;
    ColumnLayout* m_releaseSection;
    InfoRow* m_available;
    InfoRow* m_availableRow;
    InfoRow* m_channel;
    InfoRow* m_released;
    InfoRow* m_notesUrl;
    ListRow* m_notesRow;
    Button* m_openNotes;
    ListRow* m_notesProblem;
    SecondaryLabel* m_notesProblemBody;
    ColumnLayout* m_list;
    IconButton* m_check;
    Button* m_details;
    bool m_showDetails = false;
    Card* m_listCard;
    std::vector<ListRow*> m_rows;
    Card* m_daily;
    SwitchRow* m_automatic;
    ColumnLayout* m_brokenSection;
    ListRow* m_brokenWhy;
    SecondaryLabel* m_brokenWhyBody;
    Card* m_brokenCard;
    std::vector<ListRow*> m_brokenRows;
    ColumnLayout* m_behindSection;
    Card* m_behindCard;
    std::vector<ListRow*> m_behindRows;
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
