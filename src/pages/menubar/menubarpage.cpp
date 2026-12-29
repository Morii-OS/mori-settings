// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/dbus.h"
#include "base/i18n.h"
#include "base/paths.h"
#include "base/settings.h"
#include "pages/menubar/menubarmetrics.h"
#include "ui/layout.h"
#include "ui/switch.h"
#include "ui/theme.h"
#include "widgets/card.h"
#include "widgets/listrow.h"
#include "widgets/rowicon.h"
#include "widgets/sections.h"
#include "widgets/sliderrow.h"
#include "window/page.h"
#include "window/pagelist.h"
#include "window/pagetints.h"
#include "window/settingswindow.h"

using namespace cutefish::base;
using namespace cutefish::ui;
using cutefish::i18n::tr;

namespace settings {

namespace {

// What a row waits for before it can be clicked. Three kinds, because the three ways a
// control can be impossible to honour are different: a control whose hardware Settings
// already watches, a control whose hardware only the brightness service knows about, and a
// control the machine always has.
enum class Availability {
    None,
    Page,
    Backlight,
};

// The row's own words and tile. The control it stands for - the name the shell's D-Bus
// method takes, the key it writes, and what the bar shows before anyone says otherwise -
// comes from menubar::kControls, so this table cannot invent a control the shell does not
// have, and the order is the order the bar lays its cells out.
struct RowInfo
{
    menubar::Control control;
    const char* title;
    const char* glyph;
    Color tint;
    Availability availability;
    // The sidebar page whose hardware decides, for Availability::Page.
    const char* page;
};

constexpr std::array<RowInfo, menubar::kControls.size()> kRows {{
        {menubar::kControls[0], "Status Items", "defaultapps.svg", tint::grey, Availability::None, nullptr},
        {menubar::kControls[1], "Sound", "sound.svg", tint::rose, Availability::None, nullptr},
        {menubar::kControls[2], "Screen Brightness", "display.svg", tint::blue, Availability::Backlight, nullptr},
        {menubar::kControls[3], "Bluetooth", "bluetooth.svg", tint::blue, Availability::Page, "bluetooth"},
        {menubar::kControls[4], "Network", "globe-grid.svg", tint::blue, Availability::None, nullptr},
        {menubar::kControls[5], "Network Speed", "network.svg", tint::sky, Availability::None, nullptr},
        {menubar::kControls[6], "Battery", "battery.svg", tint::green, Availability::Page, "battery"},
        {menubar::kControls[7], "Notifications", "notifications.svg", tint::rose, Availability::None, nullptr},
        {menubar::kControls[8], "Dark Mode Switch", "appearance.svg", tint::teal, Availability::None, nullptr},
        {menubar::kControls[9], "Clock", "datetime.svg", tint::blue, Availability::None, nullptr},
}};
static_assert(kRows.size() == menubar::kControls.size(), "every control needs a row");

// Whether this machine has a screen the user can dim. The bar asks the same property before
// it puts its brightness cell up - mori-core's BrightnessManager reports brightnessEnabled
// only while a backlight exists - so a row here cannot offer what the bar has nowhere to
// put. A session with no brightness service at all leaves the row greyed out, which is the
// truth about that session.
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
        // The first answer is asked for in step, so the row is greyed out or clickable from
        // the frame it is built in rather than a moment later; a bus with no brightness
        // service says so at once.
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

// Which controls the menu bar shows, whether it shows its band, and how round its corners
// are: read from the shell's file, changed through the menu bar, which owns that file.
class MenuBarSettings
{
public:
    MenuBarSettings()
        : m_menuBar(dbus::Connection::session(), "org.cutefish.MenuBar", "/MenuBar", "org.cutefish.MenuBar")
    {
        const Settings shell(paths::cutefishConfig("shell"));
        for (size_t i = 0; i < kRows.size(); ++i)
            m_shown[i] = shell.boolValue(kRows[i].control.key, kRows[i].control.fallback);
        m_background = shell.boolValue(menubar::kBackgroundKey, menubar::kDefaultBackgroundShown);
        // An unset radius is not zero, it is the theme's: a bar the user never configured
        // must show the number it actually draws corners with. The theme is read once, with
        // the page, which is how often the page is built.
        m_cornerRadius = shell.contains(menubar::kRadiusKey)
                ? menubar::clampCornerRadius(int(shell.intValue(menubar::kRadiusKey, menubar::kMinCornerRadius)))
                : int(std::lround(Theme::current().smallRadius));
    }

    bool isControlShown(size_t index) const { return m_shown[index]; }

    void setControlShown(size_t index, bool shown)
    {
        if (m_shown[index] == shown)
            return;
        m_menuBar.send("setControlShown", std::string(kRows[index].control.name), shown);
        m_shown[index] = shown;
    }

    bool isBackgroundShown() const { return m_background; }
    void setBackgroundShown(bool shown)
    {
        if (m_background == shown)
            return;
        m_menuBar.send("setBackgroundShown", shown);
        m_background = shown;
    }

    int cornerRadius() const { return m_cornerRadius; }
    void setCornerRadius(int radius)
    {
        const int fitted = menubar::clampCornerRadius(radius);
        if (m_cornerRadius == fitted)
            return;
        m_menuBar.send("setCornerRadius", int32_t(fitted));
        m_cornerRadius = fitted;
    }

private:
    dbus::Proxy m_menuBar;
    std::array<bool, kRows.size()> m_shown {};
    bool m_background = menubar::kDefaultBackgroundShown;
    int m_cornerRadius = menubar::kMinCornerRadius;
};

// A control's tile, its name, and the switch that puts it on the bar or takes it off. The
// switch is the one every other Mori setting uses, so the list reads as a list of settings
// rather than as a second interface; a click anywhere on the row flips it.
class ControlRow : public ListRow
{
public:
    ControlRow(std::string text, std::string glyph, Color tint, std::string switchName)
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
        // A greyed row says "this machine has nothing for that", which the switch alone
        // does not: its tile is what the eye finds first.
        setOpacity(isEnabled() ? 1 : 0.55);
        ListRow::enabledChanged();
    }

private:
    Switch* m_switch;
};

class MenuBarPage : public Page
{
public:
    explicit MenuBarPage(SettingsWindow& window)
        : Page(window, tr("Menu Bar"))
    {
        // The band and its corners are the bar itself, so they come first, under the page's own
        // title rather than under a second one of the section's.
        Card* appearance = content()->addChild<Card>(Card::Style::List);

        SwitchRow* background = appearance->addChild<SwitchRow>(tr("Show menu bar background"));
        background->setName("menubar:background");
        background->control()->setName("menubar:backgroundSwitch");
        background->setChecked(m_settings.isBackgroundShown());
        background->onToggled = [this](bool checked) { m_settings.setBackgroundShown(checked); };

        SliderRow* radius = appearance->addChild<SliderRow>(tr("Corner radius"));
        radius->setName("menubar:cornerRadius");
        radius->setCaptions(tr("Square"), tr("Round"));
        radius->setRange(menubar::kMinCornerRadius, menubar::kMaxCornerRadius);
        radius->setStepSize(1);
        radius->setValue(m_settings.cornerRadius());
        // The bar takes its corners from this number and from nothing else, so the row shows
        // what it sent rather than waiting for a change the shell never reports back.
        radius->onMoved = [this, radius](double value) {
            m_settings.setCornerRadius(int(std::round(value)));
            radius->setValue(m_settings.cornerRadius());
        };

        Section* items = content()->addChild<Section>(tr("Menu Bar Items"));
        Card* list = items->addChild<Card>(Card::Style::List);
        list->setName("menubar:items");
        for (size_t i = 0; i < kRows.size(); ++i)
            addControl(window, list, i);

        m_note = content()->addChild<Footnote>(
                tr("The controls appear in the menu bar in this order. The Mori Bloom, the "
                   "application's menus and the Control Center are always there. A control for "
                   "hardware this machine does not have is greyed out."));
        m_note->setName("menubar:note");
    }

private:
    void addControl(SettingsWindow& window, Card* list, size_t index)
    {
        const RowInfo& info = kRows[index];
        const std::string name = std::string("menubar:") + info.control.name;
        ControlRow* row = list->addChild<ControlRow>(tr(info.title), info.glyph, info.tint, name + "Switch");
        row->setName(name);
        row->setChecked(m_settings.isControlShown(index));
        row->onToggled = [this, index](bool checked) { m_settings.setControlShown(index, checked); };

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
        }
    }

    MenuBarSettings m_settings;
    std::vector<std::unique_ptr<AvailabilityWatch>> m_watches;
    Footnote* m_note;
};

} // namespace

static const PageRegistration registration("menubar", [](SettingsWindow& window) -> std::unique_ptr<Page> {
    return std::make_unique<MenuBarPage>(window);
});

} // namespace settings
