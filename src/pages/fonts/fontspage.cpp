// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <algorithm>
#include <array>
#include <cstdio>
#include <fontconfig/fontconfig.h>
#include <string>
#include <vector>

#include "base/i18n.h"
#include "base/locale.h"
#include "base/paths.h"
#include "base/settings.h"
#include "base/thread_pool.h"
#include "cutefish/appearance/appearance.h"
#include "ui/label.h"
#include "ui/theme.h"
#include "widgets/card.h"
#include "widgets/listrow.h"
#include "widgets/rowcombobox.h"
#include "window/page.h"
#include "window/pagelist.h"

using namespace cutefish::ui;
using cutefish::appearance::Appearance;
using cutefish::i18n::format;
using cutefish::i18n::tr;

namespace settings {

namespace {

// The font families fontconfig knows: monospaced ones, and proportional ones
// that cover the language, each sorted by name.
struct FontList
{
    std::vector<std::string> general;
    std::vector<std::string> fixed;
};

std::string fcString(FcPattern* pattern, const char* object, int index)
{
    FcChar8* value = nullptr;
    if (FcPatternGetString(pattern, object, index, &value) == FcResultMatch && value)
        return reinterpret_cast<const char*>(value);
    return {};
}

// The family's English name, or else its first one in a real language.
std::string fcLangString(FcPattern* pattern, const char* object, const char* languageObject)
{
    int languageIndex = -1;
    for (int i = 0;; ++i) {
        const std::string language = fcString(pattern, languageObject, i);
        if (language.empty())
            break;
        if (language == "en")
            return fcString(pattern, object, i);
        if (language != "xx" && languageIndex == -1)
            languageIndex = i;
    }
    return fcString(pattern, object, languageIndex > 0 ? languageIndex : 0);
}

// Slow; runs off the UI thread. language is a tag such as "en-US".
FontList scanFonts(const std::string& language)
{
    FontList list;
    FcPattern* pattern = FcPatternCreate();
    if (!pattern)
        return list;
    FcObjectSet* objects = FcObjectSetBuild(FC_FAMILY, FC_FAMILYLANG, FC_CHARSET, FC_STYLE, FC_LANG, FC_SPACING,
                                            nullptr);
    if (!objects) {
        FcPatternDestroy(pattern);
        return list;
    }
    FcFontSet* fonts = FcFontList(nullptr, pattern, objects);
    FcObjectSetDestroy(objects);
    FcPatternDestroy(pattern);
    if (!fonts)
        return list;

    const auto contains = [](const std::vector<std::string>& names, const std::string& name) {
        return std::find(names.begin(), names.end(), name) != names.end();
    };
    for (int i = 0; i < fonts->nfont; ++i) {
        FcPattern* font = fonts->fonts[i];
        FcCharSet* charset = nullptr;
        if (FcPatternGetCharSet(font, FC_CHARSET, 0, &charset) != FcResultMatch || FcCharSetCount(charset) == 0)
            continue;
        const std::string family = fcLangString(font, FC_FAMILY, FC_FAMILYLANG);
        if (family.empty())
            continue;
        // Not FcPatternFormat("%{lang}"): Chrome's bundled fontconfig links its
        // newer caches as ours, and printing their lang sets indexes past our
        // language table.
        FcLangSet* languages = nullptr;
        const bool supportsLanguage = FcPatternGetLangSet(font, FC_LANG, 0, &languages) == FcResultMatch
                && FcLangSetHasLang(languages, reinterpret_cast<const FcChar8*>(language.c_str()))
                        != FcLangDifferentLang;
        int spacing = FC_PROPORTIONAL;
        if (FcPatternGetInteger(font, FC_SPACING, 0, &spacing) != FcResultMatch)
            spacing = FC_PROPORTIONAL;
        if (spacing >= FC_MONO && !contains(list.fixed, family))
            list.fixed.push_back(family);
        else if (!contains(list.general, family) && supportsLanguage)
            list.general.push_back(family);
    }
    FcFontSetDestroy(fonts);
    std::sort(list.fixed.begin(), list.fixed.end());
    std::sort(list.general.begin(), list.general.end());
    return list;
}

// ThemeManager's fallback size in cutefish-core.
constexpr int kDefaultSize = 9;
constexpr std::array<int, 11> kSizes = {8, 9, 10, 11, 12, 13, 14, 15, 16, 18, 20};
// Indexes are the hinting levels, as fontconfig names them.
constexpr std::array<const char*, 4> kHintStyles = {"hintnone", "hintslight", "hintmedium", "hintfull"};

// The weights the session offers, as the appearance stores them. Semibold is what
// Mori draws with when nothing was ever chosen - the weight the interface is
// designed at - so it is the one marked.
struct Weight
{
    int value;
    const char* name;
};
constexpr std::array<Weight, 4> kWeights = {{
    {400, "Regular"},
    {500, "Medium"},
    {600, "Semibold"},
    {700, "Bold"},
}};
constexpr int kDefaultWeight = 600;

// The offered weight nearest the stored one, for a value hand-written into the
// service's file: the row shows what choosing it would give, not nothing.
int nearestWeight(int value)
{
    int best = kWeights.front().value;
    for (const Weight& weight : kWeights) {
        if (std::abs(weight.value - value) < std::abs(best - value))
            best = weight.value;
    }
    return best;
}

// The name of an offered weight; nullptr for one the page does not list.
const char* weightName(int value)
{
    for (const Weight& weight : kWeights) {
        if (weight.value == value)
            return weight.name;
    }
    return nullptr;
}

// The session's language as fontconfig names it, such as "en-US".
std::string languageTag()
{
    std::string name = cutefish::base::Locale::system().name();
    std::replace(name.begin(), name.end(), '_', '-');
    return name;
}

std::string pointSizeText(double size)
{
    char text[32];
    snprintf(text, sizeof(text), "%g", size);
    // TRANSLATORS: a font size in points, such as "9pt".
    return format(tr("{size}pt"), {{"size", text}});
}

class FontsPage : public Page
{
public:
    explicit FontsPage(SettingsWindow& window)
        : Page(window, tr("Fonts"))
    {
        const cutefish::base::Settings services(cutefish::base::paths::cutefishConfig("services"));
        m_antiAliasing = services.boolValue("Appearance/FontAntialias", true);
        const std::string hintStyle = services.stringValue("Appearance/FontHintStyle", "hintfull");
        const auto hint = std::find(kHintStyles.begin(), kHintStyles.end(), hintStyle);
        m_hinting = hint == kHintStyles.end() ? 0 : int(hint - kHintStyles.begin());

        Card* card = content()->addChild<Card>(Card::Style::List);
        m_general = addCombo(card, tr("General font"), "fonts:general");
        m_general->onActivated = [this](int) { m_appearance.setFontFamily(m_general->currentText()); };
        m_fixed = addCombo(card, tr("Fixed font"), "fonts:fixed");
        m_general->setFontPreview(true);
        m_fixed->setFontPreview(true);
        m_fixed->onActivated = [this](int) { m_appearance.setFixedFontFamily(m_fixed->currentText()); };

        std::vector<std::string> sizes;
        for (const int size : kSizes)
            sizes.push_back(size == kDefaultSize ? format(tr("{size} (Default)"), {{"size", pointSizeText(size)}})
                                                  : pointSizeText(size));
        m_size = addCombo(card, tr("Font size"), "fonts:size");
        m_size->setItems(sizes);
        m_size->onActivated = [this](int index) { m_appearance.setFontPointSize(kSizes[size_t(index)]); };

        std::vector<std::string> weights;
        for (const Weight& weight : kWeights)
            weights.push_back(weight.value == kDefaultWeight ? format(tr("{weight} (Default)"),
                                                                      {{"weight", tr(weight.name)}})
                                                             : tr(weight.name));
        m_weight = addCombo(card, tr("Text weight"), "fonts:weight");
        m_weight->setItems(weights);
        m_weight->onActivated = [this](int index) { m_appearance.setFontWeight(kWeights[size_t(index)].value); };

        RowComboBox* hinting = addCombo(card, tr("Hinting"), "fonts:hinting");
        hinting->setItems(std::vector<std::string>{tr("None"), tr("Slight"), tr("Medium"), tr("Full")});
        hinting->setCurrentIndex(m_hinting);
        hinting->onActivated = [this](int index) {
            if (index == m_hinting)
                return;
            m_hinting = index;
            save();
        };

        // Not a picture of the choice: the labels below are drawn by the theme
        // the choice went into, so what is here is what the desktop now reads.
        Card* preview = content()->addChild<Card>(Card::Style::List);
        preview->setName("fonts:preview");
        Label* heading = preview->addChild<Label>(tr("The Mori Bloom opens"));
        heading->setName("fonts:previewHeading");
        heading->setWeight(600);
        Label* sentence = preview->addChild<Label>(
                tr("Pack my box with five dozen liquor jugs, 0123456789."));
        sentence->setName("fonts:previewSentence");
        sentence->setWrap(true);
        Label* quiet = preview->addChild<Label>(tr("A quiet line of smaller text."));
        quiet->setName("fonts:previewQuiet");
        quiet->setColor(Theme::current().disabledText);
        quiet->setFontSize(Theme::current().smallFontSize());

        SwitchRow* antiAliasing = card->addChild<SwitchRow>(tr("Anti-Aliasing"));
        antiAliasing->setName("fonts:antialias");
        antiAliasing->setSeparatorVisible(false);
        antiAliasing->setChecked(m_antiAliasing);
        antiAliasing->onToggled = [this](bool checked) {
            m_antiAliasing = checked;
            save();
        };

        m_subscription = m_appearance.changed.connect([this] { update(); });
        update();
        m_scan = cutefish::base::runInThread([language = languageTag()] { return scanFonts(language); },
                                             [this](FontList fonts) {
                                                 m_fonts = std::move(fonts);
                                                 m_general->setItems(m_fonts.general);
                                                 m_fixed->setItems(m_fonts.fixed);
                                                 update();
                                             });
    }

private:
    static RowComboBox* addCombo(Card* card, const char* text, const char* name)
    {
        ComboRow* row = card->addChild<ComboRow>(text);
        row->setSeparatorVisible(false);
        RowComboBox* combo = row->control();
        combo->setName(name);
        return combo;
    }

    static int indexOf(const std::vector<std::string>& names, const std::string& name)
    {
        const auto it = std::find(names.begin(), names.end(), name);
        return it == names.end() ? -1 : int(it - names.begin());
    }

    void update()
    {
        // A family missing from the list leaves the box on the first one.
        if (const int index = indexOf(m_fonts.general, m_appearance.fontFamily()); index >= 0)
            m_general->setCurrentIndex(index);
        if (const int index = indexOf(m_fonts.fixed, m_appearance.fixedFontFamily()); index >= 0)
            m_fixed->setCurrentIndex(index);
        // The menu marks the default; the box shows only the size.
        const double size = m_appearance.fontPointSize();
        const auto it = std::find(kSizes.begin(), kSizes.end(), size);
        m_size->setCurrentIndex(it == kSizes.end() ? -1 : int(it - kSizes.begin()));
        m_size->setDisplayText(pointSizeText(size));

        // The weight the session holds, which a hand-edited file can set to
        // something between the four: the row names the one it is nearest.
        const int weight = m_appearance.fontWeight();
        const int index = int(std::find_if(kWeights.begin(), kWeights.end(),
                                           [weight](const Weight& w) { return w.value == weight; })
                              - kWeights.begin());
        m_weight->setCurrentIndex(index < int(kWeights.size()) ? index : -1);
        m_weight->setDisplayText(tr(weightName(nearestWeight(weight))));
    }

    void save() { m_appearance.setFontRendering(m_antiAliasing, kHintStyles[size_t(m_hinting)]); }

    Appearance m_appearance;
    cutefish::base::Subscription m_subscription;
    cutefish::base::Job m_scan;
    FontList m_fonts;
    RowComboBox* m_general;
    RowComboBox* m_fixed;
    RowComboBox* m_size;
    RowComboBox* m_weight;
    bool m_antiAliasing = true;
    int m_hinting = 3;
};

} // namespace

static const PageRegistration registration("fonts", [](SettingsWindow& window) -> std::unique_ptr<Page> {
    return std::make_unique<FontsPage>(window);
});

} // namespace settings
