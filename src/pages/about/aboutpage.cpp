// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <cmath>

#include "base/i18n.h"
#include "pages/about/aboutinfo.h"
#include "pages/about/devicename.h"
#include "ui/branding.h"
#include "ui/label.h"
#include "ui/cell_layout.h"
#include "ui/text_field.h"
#include "ui/theme.h"
#include "widgets/card.h"
#include "widgets/listrow.h"
#include "widgets/metrics.h"
#include "widgets/picture.h"
#include "widgets/sections.h"
#include "window/page.h"
#include "window/pagelist.h"
#include "window/settingswindow.h"

using namespace cutefish::ui;
using cutefish::i18n::format;
using cutefish::i18n::tr;

namespace settings {

// Bluetooth names are at most 248 bytes.
static constexpr size_t kNameLength = 248;

// The brand mark's side, three of the page's 32 px steps.
static constexpr double kBrandMark = 96;

namespace {

class AboutPage : public Page
{
public:
    explicit AboutPage(SettingsWindow& window)
        : Page(window, tr("About"))
    {
        // A nested layout never grows past its children's width, so it is
        // centred itself rather than filled.
        ColumnLayout* brand = content()->addChild<ColumnLayout>();
        brand->setSpacing(metrics::s);
        LayoutHints brandHints{.horizontalAlignment = Alignment::Center};
        brandHints.margins.top = metrics::l;
        brand->setLayoutHints(brandHints);
        // Mori's own mark. This page used to carry the eye logo of the desktop Mori
        // derives from - on the one screen where a person asks what they are running -
        // then a copy of the bloom redrawn here in three sage tones, which drifted from
        // the master the moment the master changed. Both are gone: the file now comes
        // from the toolkit's branding resolver, the same one the menu bar, the login
        // screen and the boot splash ask, so the mark here is the mark everywhere and it
        // arrives in the ink this theme's ground needs rather than a fixed colour.
        Picture* logo = brand->addChild<Picture>(
                cutefish::ui::branding::markFile(Theme::current().darkMode,
                                                 cutefish::ui::branding::Variant::Tone));
        logo->setName("about:brand");
        // A square of the mark's own, on the page's grid: three of the 32 px steps. The
        // tone master carries the fold measured off the reference, which is what wants
        // the room; the bar and the panels take the symbolic master at their own sizes.
        logo->setLayoutHints({.preferredWidth = kBrandMark, .preferredHeight = kBrandMark,
                              .horizontalAlignment = Alignment::Center, .verticalAlignment = Alignment::Start});
        // The wordmark names the system it is describing. It used to be the literal
        // "Cutefish" while the line beneath it read "Running on Mori OS", so the one page
        // that answers "what is this computer running" contradicted itself on sight - and
        // about::isCutefishSystem(), which the "Running on" line is gated on, is exactly
        // the check that had already decided the system was not Cutefish.
        Label* name = brand->addChild<Label>(about::productName().c_str());
        name->setName("about:product");
        name->setFontSize(metrics::points(22));
        name->setWeight(700);
        // Mori's own emphasis: the accent the user chose, which is what every other page on
        // this list colours one thing with. The wordmark used to carry a sage written out
        // here, a colour that is neither the theme's nor in the brand palette, and the design
        // rules say a view takes its colour from the theme rather than picking one.
        name->setColor(Theme::current().highlight);
        name->setLayoutHints({.horizontalAlignment = Alignment::Center, .verticalAlignment = Alignment::Start});
        // Only when the wordmark above is not the whole answer: a Debian or a Fedora
        // underneath Mori says so, and a Mori install has just said it.
        if (!about::isMoriSystem() && !about::isCutefishSystem()) {
            SecondaryLabel* runningOn = brand->addChild<SecondaryLabel>(
                    format(tr("Running on {system}"), {{"system", about::prettyProductName()}}));
            runningOn->setName("about:running-on");
            runningOn->setLayoutHints({.horizontalAlignment = Alignment::Center, .verticalAlignment = Alignment::Start});
        }

        Card* card = content()->addChild<Card>(Card::Style::List);
        ListRow* nameRow = card->addChild<ListRow>(tr("Device name"));
        nameRow->setInteractive(false);
        m_nameRow = nameRow;
        m_name = nameRow->addContent<TextField>();
        m_name->setName("about:name");
        m_name->setFrameVisible(false);
        m_name->setRightAligned(true);
        m_name->setTextMargins(0, 0);
        m_name->setText(m_deviceName.name());
        m_name->onTextChanged = [this] {
            if (m_name->text().size() > kNameLength) {
                std::string text = m_name->text();
                // Not inside a character.
                size_t end = kNameLength;
                while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80)
                    --end;
                text.resize(end);
                m_name->setText(text);
            }
        };
        // Return keeps the field focused and selects the whole name; this
        // comes before onEditingFinished.
        m_name->onAccepted = [this] { m_selectOnFinish = true; };
        m_name->onEditingFinished = [this] {
            if (m_name->text().empty())
                m_name->setText(m_deviceName.name());
            else
                m_deviceName.setName(m_name->text());
            if (m_selectOnFinish) {
                m_selectOnFinish = false;
                m_name->selectAll();
            }
        };
        m_nameChanged = m_deviceName.changed.connect([this] {
            // Setting the same text again would drop the selection.
            if (m_name->text() != m_deviceName.name())
                m_name->setText(m_deviceName.name());
        });
        const std::string model = about::computerModel();
        if (!model.empty())
            card->addChild<InfoRow>(tr("Model"), model)->setName("about:info");
        card->addChild<InfoRow>(tr("System version"), about::prettyProductName())->setName("about:info");
        card->addChild<InfoRow>(tr("System type"), about::architecture())->setName("about:info");
        card->addChild<InfoRow>(tr("Kernel version"), about::kernelVersion())->setName("about:info");
        card->addChild<InfoRow>(tr("Processor"), about::processor())->setName("about:info");
        card->addChild<InfoRow>(tr("RAM"), about::memorySize())->setName("about:info");
        card->addChild<InfoRow>(tr("Internal storage"), about::internalStorage())->setName("about:info");

        Card* licensesCard = content()->addChild<Card>(Card::Style::List);
        NavigationItem* licenses = licensesCard->addChild<NavigationItem>(tr("Open-Source Licenses"));
        licenses->setName("about:licenses");
        licenses->onClicked = [&window] { window.pushPage("licenses"); };
    }

protected:
    void layout() override
    {
        // As wide as an InfoRow's value may grow, and as tall as a row
        // leaves, so the name sits where the values do; a right-aligned field
        // keeps 1.5 px past its text for the caret.
        const double cap = std::round(m_nameRow->geometry().width * 0.65);
        if (m_name->layoutHints().maximumWidth != cap) {
            LayoutHints hints{.fillWidth = true,
                              .preferredHeight = metrics::rowHeight - metrics::rowVerticalPadding,
                              .maximumWidth = cap};
            hints.margins.right = -1.5;
            m_name->setLayoutHints(hints);
        }
        Page::layout();
    }

private:
    DeviceName m_deviceName;
    ListRow* m_nameRow;
    TextField* m_name;
    bool m_selectOnFinish = false;
    cutefish::base::Subscription m_nameChanged;
};

} // namespace

static const PageRegistration registration("about", [](SettingsWindow& window) -> std::unique_ptr<Page> {
    return std::make_unique<AboutPage>(window);
});

} // namespace settings
