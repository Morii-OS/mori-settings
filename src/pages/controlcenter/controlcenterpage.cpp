// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/dbus.h"
#include "base/i18n.h"
#include "pages/controlcenter/controlcentersettings.h"
#include "pages/controlcenter/controlcentermetrics.h"
#include "pages/input/availability.h"
#include "ui/layout.h"
#include "ui/switch.h"
#include "widgets/card.h"
#include "widgets/listrow.h"
#include "widgets/rowicon.h"
#include "widgets/sections.h"
#include "window/page.h"
#include "window/pagelist.h"
#include "window/pagetints.h"
#include "window/settingswindow.h"

using namespace cutefish::base;
using namespace cutefish::ui;
using cutefish::i18n::tr;

namespace settings {

namespace {

// Why a row might not be there to click. Three kinds, because the three ways a card can be
// impossible are different: hardware Settings already watches for another page, a service only
// the shell's own availability check knows about, and something every machine has.
enum class Availability {
    None,
    Page,
    Backlight,
    PrivacyService,
};

// A row's own words and tile, one per card and in the panel's order. What the card *is* - the
// name org.cutefish.ControlCenter takes and the key shell.conf remembers - comes from
// controlcenter::kCards, so this table cannot invent a card the panel does not have.
struct RowInfo
{
    const char* title;
    const char* glyph;
    Color tint;
    Availability availability;
    // The sidebar page whose hardware decides, for Availability::Page.
    const char* page;
};

constexpr std::array<RowInfo, controlcenter::kCount> kRows {{
        {"Wi-Fi", "wifi.svg", tint::blue, Availability::None, nullptr},
        {"Ethernet", "network.svg", tint::blue, Availability::None, nullptr},
        {"Bluetooth", "bluetooth.svg", tint::blue, Availability::Page, "bluetooth"},
        {"Now Playing", "play.svg", tint::orange, Availability::None, nullptr},
        {"Dark Mode", "appearance.svg", tint::teal, Availability::None, nullptr},
        {"Do Not Disturb", "notifications.svg", tint::rose, Availability::None, nullptr},
        {"Camera", "camera.svg", tint::indigo, Availability::PrivacyService, nullptr},
        {"Microphone", "microphone.svg", tint::indigo, Availability::PrivacyService, nullptr},
        {"Battery", "battery.svg", tint::green, Availability::Page, "battery"},
        {"Night Shift", "night-shift.svg", tint::amber, Availability::None, nullptr},
        {"Screenshot", "screenshot.svg", tint::sky, Availability::None, nullptr},
        {"Record Screen", "record.svg", tint::rose, Availability::None, nullptr},
        {"Caffeine", "cup.svg", tint::amber, Availability::None, nullptr},
        {"Screen Brightness", "display.svg", tint::blue, Availability::Backlight, nullptr},
        {"Sound", "sound.svg", tint::rose, Availability::None, nullptr},
        {"Power Buttons", "power.svg", tint::grey, Availability::None, nullptr},
        {"Device Usage", "accounts.svg", tint::violet, Availability::None, nullptr},
}};
static_assert(kRows.size() == controlcenter::kCount, "every card needs a row");

// Whether this machine has a screen the user can dim. The panel asks the same property before it
// puts its brightness module up - mori-core's BrightnessManager reports brightnessEnabled only
// while a backlight exists - so a row here cannot offer what the panel has nowhere to put. A
// session with no brightness service at all leaves the row greyed out, which is the truth about
// that session.
class BacklightAvailability final : public AvailabilityWatch
{
public:
    explicit BacklightAvailability(AvailabilityCallback callback)
        : m_brightness(dbus::Connection::session(), "org.cutefish.Services", "/org/cutefish/Services/Brightness",
                       "org.cutefish.Services.Brightness")
        , m_callback(std::move(callback))
    {
        m_changed = m_brightness.onSignal("brightnessChanged", [this](const dbus::Message&) { read(); });
        m_displays = m_brightness.onSignal("displaysChanged", [this](const dbus::Message&) { read(); });
        m_callback(m_brightness.property<bool>("brightnessEnabled").value_or(false));
    }

private:
    void read()
    {
        m_call = m_brightness.getPropertyAsync("brightnessEnabled", [this](const dbus::Reply& reply) {
            const auto value = reply.value<dbus::Variant>();
            m_callback(value ? value->value<bool>(false) : false);
        });
    }

    dbus::Proxy m_brightness;
    AvailabilityCallback m_callback;
    dbus::Match m_changed;
    dbus::Match m_displays;
    dbus::PendingCall m_call;
};

// A card's tile, its name, and the switch that puts it in the Control Center or takes it out.
// The switch is the one every other Mori row uses, and the tile is the menu bar page's, so the
// two pages that manage the shell's controls read as one page twice rather than as two
// interfaces. A click anywhere on the row flips it.
class CardRow : public ListRow
{
public:
    CardRow(std::string text, std::string glyph, Color tint, std::string switchName)
        : ListRow(std::move(text))
    {
        setLeading<RowIcon>(std::move(glyph), tint);
        m_switch = addContent<Switch>();
        m_switch->setName(std::move(switchName));
        setTrailingSwitchPadding(m_switch);
        m_switch->onToggled = [this](bool checked) {
            if (onToggled)
                onToggled(checked);
        };
        onClicked = [this] {
            m_switch->setChecked(!m_switch->isChecked());
            if (onToggled)
                onToggled(m_switch->isChecked());
        };
    }

    void setChecked(bool checked) { m_switch->setChecked(checked); }

    std::function<void(bool checked)> onToggled;

protected:
    void enabledChanged() override
    {
        // A greyed row is the page saying "this machine has nothing for that", which a dimmed
        // switch alone does not: the tile is what the eye finds first.
        setOpacity(isEnabled() ? 1 : 0.55);
        ListRow::enabledChanged();
    }

private:
    Switch* m_switch;
};

class ControlCenterPage : public Page
{
public:
    explicit ControlCenterPage(SettingsWindow& window)
        : Page(window, tr("Control Center"))
    {
        Section* modules = content()->addChild<Section>(tr("Control Center Modules"));
        Footnote* note = modules->addChild<Footnote>(
                tr("These are the controls the panel holds. A control for hardware this machine "
                   "does not have is greyed out, and a card taken out is gone from the panel "
                   "until it is put back."));
        note->setName("controlcenter:note");
        Card* list = modules->addChild<Card>(Card::Style::List);
        list->setName("controlcenter:cards");
        for (std::size_t i = 0; i < kRows.size(); ++i)
            addCard(window, list, i);
    }

private:
    void addCard(SettingsWindow& window, Card* list, std::size_t index)
    {
        const RowInfo& info = kRows[index];
        const std::string name = std::string("controlcenter:") + controlcenter::kCards[index].name;
        CardRow* row = list->addChild<CardRow>(tr(info.title), info.glyph, info.tint, name + "Switch");
        row->setName(name);
        row->setChecked(m_settings.isCardShown(index));
        row->onToggled = [this, index](bool checked) { m_settings.setCardShown(index, checked); };

        if (info.availability == Availability::Page) {
            const PageInfo* page = findPage(info.page);
            if (page && page->watchAvailability) {
                row->setEnabled(page->initiallyAvailable);
                m_watches.push_back(
                        page->watchAvailability(window, [row](bool available) { row->setEnabled(available); }));
            }
        } else if (info.availability == Availability::Backlight) {
            row->setEnabled(false);
            m_watches.push_back(
                    std::make_unique<BacklightAvailability>([row](bool available) { row->setEnabled(available); }));
        } else if (info.availability == Availability::PrivacyService) {
            // The same answer the panel works from: the privacy service owns that directory and
            // writes its switches into it, so no directory means no camera or microphone to
            // offer. Asked once, on the loop's next turn.
            row->setEnabled(false);
            m_watches.push_back(answerOnce(std::filesystem::is_directory("/var/lib/cutefish-privacy"),
                                           [row](bool available) { row->setEnabled(available); }));
        }
    }

    ControlCenterSettings m_settings;
    std::vector<std::unique_ptr<AvailabilityWatch>> m_watches;
};

} // namespace

static const PageRegistration registration("controlcenter", [](SettingsWindow& window) -> std::unique_ptr<Page> {
    return std::make_unique<ControlCenterPage>(window);
});

} // namespace settings
