// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <array>
#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/dbus.h"
#include "base/i18n.h"
#include "pages/menubar/menubarsettings.h"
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

// What a row waits for before it can be clicked. Three kinds, because the three ways a control
// can be impossible to honour are different: hardware Settings already watches, hardware only
// the brightness service knows about, and something every machine has.
enum class Availability {
    None,
    Page,
    Backlight,
};

// A row's own words and tile, one per control and in the shell's order. What the control *is* -
// the name the bar's D-Bus method takes, the key it writes, and what the bar shows before anyone
// says otherwise - comes from menubar::kControls, so this table cannot invent a control the
// shell does not have.
struct RowInfo
{
    const char* title;
    const char* glyph;
    Color tint;
    Availability availability;
    // The sidebar page whose hardware decides, for Availability::Page.
    const char* page;
};

constexpr std::array<RowInfo, menubar::kControls.size()> kRows {{
        {"Status Items", "defaultapps.svg", tint::grey, Availability::None, nullptr},
        {"Sound", "sound.svg", tint::rose, Availability::None, nullptr},
        {"Screen Brightness", "display.svg", tint::blue, Availability::Backlight, nullptr},
        {"Bluetooth", "bluetooth.svg", tint::blue, Availability::Page, "bluetooth"},
        {"Network", "globe-grid.svg", tint::blue, Availability::None, nullptr},
        {"Network Speed", "network.svg", tint::sky, Availability::None, nullptr},
        {"Battery", "battery.svg", tint::green, Availability::Page, "battery"},
        {"Notifications", "notifications.svg", tint::rose, Availability::None, nullptr},
        {"Dark Mode Switch", "appearance.svg", tint::teal, Availability::None, nullptr},
        {"Clock", "datetime.svg", tint::blue, Availability::None, nullptr},
}};
static_assert(kRows.size() == menubar::kControls.size(), "every control needs a row");

// Whether this machine has a screen the user can dim. The bar asks the same property before it
// puts its brightness cell up - mori-core's BrightnessManager reports brightnessEnabled only
// while a backlight exists - so a row here cannot offer what the bar has nowhere to put. A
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
        // The first answer is asked for in step, so the row is greyed out or clickable from the
        // frame it is built in rather than a moment later; a bus with no such service says so at
        // once.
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

// A control's tile, its name, and the switch that puts it on the bar or takes it off. The switch
// is the one every other Mori row uses, so the list reads as a list of settings rather than as a
// second interface; a click anywhere on the row flips it.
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
        // A greyed row is the page saying "this machine has nothing for that", which a dimmed
        // switch alone does not: the tile is what the eye finds first.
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
        // The bar itself comes first: whether it shows its band at all, and the three numbers
        // that say what that band is - its corners, its height, the room its marks keep. They
        // sit under the page's own title rather than under a second one of a section's,
        // because they are one thing: the strip of glass across the top of the screen.
        Card* band = content()->addChild<Card>(Card::Style::List);
        band->setName("menubar:band");

        SwitchRow* background = band->addChild<SwitchRow>(tr("Show menu bar background"));
        background->setName("menubar:background");
        background->control()->setName("menubar:backgroundSwitch");
        background->setChecked(m_settings.isBackgroundShown());
        background->onToggled = [this](bool checked) { m_settings.setBackgroundShown(checked); };

        SliderRow* radius = band->addChild<SliderRow>(tr("Corner radius"));
        radius->setName("menubar:cornerRadius");
        radius->setCaptions(tr("Square"), tr("Round"));
        radius->setRange(menubar::kMinCornerRadius, menubar::kMaxCornerRadius);
        radius->setStepSize(1);
        radius->setValue(effectiveCornerRadius());
        // The bar takes its corners - and the corners of every menu and panel that hangs from it
        // - from this number alone, so the row shows what it sent rather than waiting for a
        // change the shell never reports back.
        radius->onMoved = [this, radius](double value) {
            m_settings.setCornerRadius(int(std::round(value)));
            radius->setValue(effectiveCornerRadius());
        };

        // The band's height is geometry on its own: the bar gets taller and the marks in it
        // do not, they stay the size the identity sheet gives them and re-centre. The row
        // shows the number it sent, because a slider that drifts back to the file reads as a
        // setting that was refused.
        SliderRow* height = band->addChild<SliderRow>(tr("Menu bar height"));
        height->setName("menubar:height");
        height->setCaptions(tr("Slim"), tr("Tall"));
        height->setRange(menubar::kMinHeight, menubar::kMaxHeight);
        height->setStepSize(1);
        height->setValue(m_settings.height());
        height->onMoved = [this, height](double value) {
            m_settings.setHeight(int(std::round(value)));
            height->setValue(m_settings.height());
        };

        // One number spaces the whole row - the marks at both ends of the bar, the
        // application's menus and the items applications put in the bar - and it moves the
        // ground between the marks rather than the marks themselves.
        SliderRow* gap = band->addChild<SliderRow>(tr("Icon spacing"));
        gap->setName("menubar:iconGap");
        gap->setCaptions(tr("Tight"), tr("Roomy"));
        gap->setRange(menubar::kMinIconGap, menubar::kMaxIconGap);
        gap->setStepSize(1);
        gap->setValue(m_settings.iconGap());
        gap->onMoved = [this, gap](double value) {
            m_settings.setIconGap(int(std::round(value)));
            gap->setValue(m_settings.iconGap());
        };

        Section* items = content()->addChild<Section>(tr("Menu Bar Items"));
        Card* list = items->addChild<Card>(Card::Style::List);
        list->setName("menubar:items");
        for (std::size_t i = 0; i < kRows.size(); ++i)
            addControl(window, list, i);

        content()->addChild<Footnote>(
                tr("The controls appear in the menu bar in this order. The Mori Bloom, the "
                   "application's menus and the Control Center are always there. A control for "
                   "hardware this machine does not have is greyed out."))->setName("menubar:note");
    }

private:
    // The corners the bar actually draws: its own number, or the theme's when nobody chose one.
    int effectiveCornerRadius() const
    {
        const int stored = m_settings.cornerRadius();
        return stored == MenuBarSettings::kUnsetCornerRadius
                ? int(std::lround(Theme::current().smallRadius))
                : stored;
    }

    void addControl(SettingsWindow& window, Card* list, std::size_t index)
    {
        const RowInfo& info = kRows[index];
        const std::string name = std::string("menubar:") + menubar::kControls[index].name;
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
};

} // namespace

static const PageRegistration registration("menubar", [](SettingsWindow& window) -> std::unique_ptr<Page> {
    return std::make_unique<MenuBarPage>(window);
});

} // namespace settings
