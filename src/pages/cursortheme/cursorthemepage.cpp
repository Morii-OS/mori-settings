// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <algorithm>
#include <cmath>

#include "base/i18n.h"
#include "cutefish/appearance/appearance.h"
#include "pages/cursortheme/cursorthemes.h"
#include "ui/image_view.h"
#include "ui/label.h"
#include "ui/layout.h"
#include "ui/cell_layout.h"
#include "ui/slider.h"
#include "ui/switch.h"
#include "widgets/card.h"
#include "widgets/listrow.h"
#include "widgets/imageselectionitem.h"
#include "widgets/metrics.h"
#include "widgets/sections.h"
#include "widgets/sliderrow.h"
#include "widgets/tilegrid.h"
#include "window/page.h"
#include "window/pagelist.h"

using namespace cutefish::ui;
using cutefish::appearance::Appearance;
using cutefish::i18n::tr;

namespace settings {

namespace {

constexpr double kIconSize = 24;

// The theme's example cursor, centred and scaled to the tile's icon size.
class CursorPreview : public ImageView
{
public:
    explicit CursorPreview(const Image& image)
    {
        setImage(image);
        setFillMode(FillMode::PreserveAspectFit);
    }

    SizeF sizeHint() const override { return {kIconSize, kIconSize}; }
};

class CursorThemePage : public Page
{
public:
    explicit CursorThemePage(SettingsWindow& window)
        : Page(window, tr("Cursor Style"))
        , m_themes(CursorTheme::installed())
    {
        Section* themes = content()->addChild<Section>(tr("Cursor theme"));
        Card* card = themes->addChild<Card>();
        TileGrid* grid = card->addChild<TileGrid>(SizeF{104 + metrics::tileSpacing, 104}, metrics::m);
        grid->setVisible(!m_themes.themes.empty());
        for (const CursorTheme& theme : m_themes.themes) {
            auto* item = grid->addChild<ImageSelectionItem>(std::make_unique<CursorPreview>(theme.preview()),
                                                            theme.name, SizeF{104, 64}, 0);
            const std::string id = theme.id;
            item->onClicked = [this, id] {
                if (themeIndex(m_appearance.cursorTheme()) == themeIndex(id))
                    return;
                m_appearance.setCursorTheme(id);
                // Naming a pointer is a choice, and a choice is the end of the
                // mode making it - otherwise the next sunset quietly undoes it.
                if (m_appearance.cursorFollowsTheme())
                    m_appearance.setCursorFollowsTheme(false);
            };
            m_items.push_back(item);
        }

        // The tiles above show a name; this says who chose it.
        Card* follow = themes->addChild<Card>(Card::Style::List);
        m_follows = follow->addChild<SwitchRow>(tr("Follow Light and Dark Mode"));
        m_follows->setSeparatorVisible(false);
        m_follows->setName("cursortheme:follows");
        m_follows->control()->setName("cursortheme:followsSwitch");
        m_follows->onToggled = [this](bool checked) { m_appearance.setCursorFollowsTheme(checked); };

        Section* size = content()->addChild<Section>(tr("Cursor size"));
        Card* sizeCard = size->addChild<Card>();
        RowLayout* row = sizeCard->addChild<RowLayout>();
        row->setSpacing(metrics::rowSpacing);
        m_slider = row->addChild<RowSlider>();
        m_slider->slider()->setRange(16, 64);
        m_slider->slider()->setStepSize(8);
        m_slider->slider()->setStepped(true);
        m_slider->slider()->onMoved = [this](double value) {
            m_appearance.setCursorSize(std::clamp(int(std::round(value)), 16, 64));
        };
        m_size = row->addChild<Label>();

        m_subscription = m_appearance.changed.connect([this] { update(); });
        update();
    }

private:
    int themeIndex(const std::string& theme) const
    {
        const std::string id = theme == "default" ? m_themes.defaultTheme : theme;
        for (size_t i = 0; i < m_themes.themes.size(); ++i) {
            if (m_themes.themes[i].id == id)
                return int(i);
        }
        return -1;
    }

    void update()
    {
        const int current = themeIndex(m_appearance.cursorTheme().empty() ? "default" : m_appearance.cursorTheme());
        for (size_t i = 0; i < m_items.size(); ++i)
            m_items[i]->setChecked(int(i) == current);
        m_follows->setChecked(m_appearance.cursorFollowsTheme());
        const int size = std::clamp(m_appearance.cursorSize(), 16, 64);
        m_slider->slider()->setValue(size);
        m_size->setText(std::to_string(size));
    }

    Appearance m_appearance;
    cutefish::base::Subscription m_subscription;
    CursorTheme::List m_themes;
    std::vector<ImageSelectionItem*> m_items;
    SwitchRow* m_follows;
    RowSlider* m_slider;
    Label* m_size;
};

} // namespace

static const PageRegistration registration("cursortheme", [](SettingsWindow& window) -> std::unique_ptr<Page> {
    return std::make_unique<CursorThemePage>(window);
});

} // namespace settings
