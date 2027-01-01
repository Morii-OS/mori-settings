// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "window/pagelist.h"

#include <map>

#include "base/i18n.h"
#include "window/page.h"
#include "window/pagetints.h"

using namespace cutefish::ui;
using cutefish::i18n::tr;
using cutefish::i18n::trNoop;

namespace settings {

static std::vector<PageInfo> makePages()
{
    std::vector<PageInfo> pages;
    const auto add = [&pages](PageInfo page) { pages.push_back(std::move(page)); };

    // The sections, numbered in sidebar order against kGroupTitles below. A page
    // names the section it sits in rather than carrying a bare number, so adding
    // a section means adding a name in one place and using it in the other.
    enum Section
    {
        Network = 1,
        Personalization,
        System,
        PrivacySecurity,
        Input,
    };

    // Sidebar pages, in sidebar order, sorted into the named sections below.
    // Ethernet and Bluetooth join the first one once their hardware is found,
    // after Wi-Fi; the order here is the order the sidebar's headers describe.
    add({.id = "wlan", .name = "wlan", .title = trNoop("Wi-Fi"), .icon = "wifi.svg",
         .iconColor = tint::blue, .group = Network,
         .keywords = trNoop("wireless, WLAN, network, internet, password, DNS, IP address")});
    add({.id = "ethernet", .name = "ethernet", .title = trNoop("Ethernet"), .icon = "network.svg",
         .iconColor = tint::blue, .group = Network,
         .keywords = trNoop("wired, LAN, network, internet, cable, IP address"), .initiallyAvailable = false});
    add({.id = "bluetooth", .name = "bluetooth", .title = trNoop("Bluetooth"), .icon = "bluetooth.svg",
         .iconColor = tint::blue, .group = Network,
         .keywords = trNoop("wireless, devices, pairing, headphones"), .initiallyAvailable = false});
    add({.id = "network", .name = "network", .title = trNoop("Network"), .icon = "globe-grid.svg",
         .iconColor = tint::blue, .group = Network,
         .keywords = trNoop("VPN, proxy, hotspot, tethering, internet")});
    add({.id = "appearance", .name = "appearance", .title = trNoop("Appearance"), .icon = "appearance.svg",
         .iconColor = tint::teal, .group = Personalization,
         .keywords = trNoop("theme, dark mode, light mode, accent color, dim wallpaper")});
    add({.id = "background", .name = "background", .title = trNoop("Wallpaper"), .icon = "wallpaper.svg",
         .iconColor = tint::sage, .group = Personalization,
         .keywords = trNoop("background, desktop picture, image")});
    add({.id = "dock", .name = "dock", .title = trNoop("Dock & Desktop"), .icon = "dock.svg",
         .iconColor = tint::violet, .group = Personalization,
         .keywords = trNoop("taskbar, position, size, icon size, dock background, magnification, auto hide, "
                            "glass effect")});
    add({.id = "display", .name = "display", .title = trNoop("Display"), .icon = "display.svg",
         .iconColor = tint::blue, .group = Personalization,
         .keywords = trNoop("monitor, screen, resolution, refresh rate, scaling, brightness, rotation")});
    add({.id = "menubar", .name = "menubar", .title = trNoop("Menu Bar"), .icon = "menubar.svg",
         .iconColor = tint::grey, .group = Personalization,
         .keywords = trNoop("top bar, controls, Wi-Fi, Bluetooth, battery, sound, volume, corner radius, rounded, "
                            "clock, date, time, notifications, dark mode, theme, network speed, bandwidth, upload, "
                            "download, brightness, status items, indicators, menu bar items")});
    add({.id = "controlcenter", .name = "controlcenter", .title = trNoop("Control Center"),
         .icon = "controlcenter.svg", .iconColor = tint::graphite, .group = Personalization,
         .keywords = trNoop("modules, cards, toggles, Wi-Fi, Bluetooth, dark mode, do not disturb, camera, "
                            "microphone, battery, night shift, screenshot, record screen, caffeine, brightness, "
                            "sound, volume, power buttons, lock, restart, shut down, now playing")});
    add({.id = "general", .name = "general", .title = trNoop("General"), .icon = "general.svg",
         .iconColor = tint::grey, .group = System,
         .keywords = trNoop("about, language, region, date, time, default apps, software update")});
    add({.id = "notifications", .name = "notifications", .title = trNoop("Notifications"),
         .icon = "notifications.svg", .iconColor = tint::rose, .group = System,
         .keywords = trNoop("do not disturb, banners, alerts")});
    add({.id = "sound", .name = "sound", .title = trNoop("Sound"), .icon = "sound.svg",
         .iconColor = tint::rose, .group = System,
         .keywords = trNoop("audio, volume, speakers, headphones, microphone, input, output")});
    add({.id = "power", .name = "power", .title = trNoop("Power"), .icon = "power.svg",
         .iconColor = tint::orange, .group = System,
         .keywords = trNoop("energy, performance, power saving, sleep, turn off display")});
    add({.id = "battery", .name = "battery", .title = trNoop("Battery"), .icon = "battery.svg",
         .iconColor = tint::green, .group = System,
         .keywords = trNoop("charge, charging limit, battery health, capacity, history, percentage")});
    add({.id = "privacy", .name = "privacy", .title = trNoop("Privacy"), .icon = "lock.svg",
         .iconColor = tint::blue, .group = PrivacySecurity,
         .keywords = trNoop("computer control, agents, allowed apps, permissions, device access, camera, microphone")});
    add({.id = "fingerprint", .name = "fingerprint", .title = trNoop("Fingerprint"), .icon = "fingerprint.svg",
         .iconColor = tint::rose, .group = PrivacySecurity,
         .keywords = trNoop("fingerprint reader, sensor, biometrics, unlock, authenticate, scan, finger"),
         .initiallyAvailable = false});
    add({.id = "accounts", .name = "accounts", .title = trNoop("Users"), .icon = "accounts.svg",
         .iconColor = tint::amber, .group = PrivacySecurity,
         .keywords = trNoop("accounts, password, login, administrator, avatar")});
    add({.id = "keyboard", .name = "keyboard", .title = trNoop("Keyboard"), .icon = "keyboard.svg",
         .iconColor = tint::indigo, .group = Input,
         .keywords = trNoop("input method, key repeat, keyboard style")});
    add({.id = "mouse", .name = "mouse", .title = trNoop("Mouse"), .icon = "cursor.svg",
         .iconColor = tint::sky, .group = Input,
         .keywords = trNoop("pointer speed, acceleration, natural scrolling, left-handed")});
    add({.id = "touchpad", .name = "touchpad", .title = trNoop("Touchpad"), .icon = "touchpad.svg",
         .iconColor = tint::grey, .group = Input,
         .keywords = trNoop("trackpad, tap to click, natural scrolling, secondary click, pointer speed")});
    add({.id = "touchscreen", .name = "touchscreen", .title = trNoop("Touchscreen"), .icon = "touchscreen.svg",
         .iconColor = tint::grey, .group = Input,
         .keywords = trNoop("touch, touch screen, touch panel")});

    // Sub pages, opened from inside a sidebar page; search lists them after it.
    add({.id = "about", .name = "about", .title = trNoop("About"), .icon = "about.svg",
         .iconColor = tint::sky,
         .keywords = trNoop("system, version, kernel, processor, memory, storage, hardware"),
         .parentId = "general"});
    add({.id = "language", .name = "language", .title = trNoop("Language & Region"), .icon = "globe.svg",
         .iconColor = tint::sky,
         .keywords = trNoop("region, locale, system language, country, formats, first day of week, measurement "
                            "system, temperature"),
         .parentId = "general"});
    add({.id = "datetime", .name = "datetime", .title = trNoop("Date & Time"), .icon = "datetime.svg",
         .iconColor = tint::blue,
         .keywords = trNoop("clock, time zone, 24-hour time, NTP, sync"),
         .parentId = "general"});
    add({.id = "defaultapps", .name = "defaultapps", .title = trNoop("Default Apps"),
         .icon = "defaultapps.svg", .iconColor = tint::blue,
         .keywords = trNoop("web browser, email client, terminal"),
         .parentId = "general"});
    add({.id = "softwareupdate", .name = "softwareupdate", .title = trNoop("Software Update"),
         .icon = "softwareupdate.svg", .iconColor = tint::grey,
         .keywords = trNoop("updates, upgrade, packages, security, install, restart"),
         .parentId = "general"});
    add({.id = "vpn", .name = "vpn", .title = trNoop("VPN"), .icon = "vpn.svg",
         .iconColor = tint::graphite, .keywords = trNoop("VPN, WireGuard, OpenVPN, tunnel, network"),
         .parentId = "network"});
    add({.id = "proxy", .name = "proxy", .title = trNoop("Proxy"), .icon = "proxy.svg",
         .iconColor = tint::blue, .keywords = trNoop("HTTP, HTTPS, SOCKS, FTP, PAC, network"),
         .parentId = "network"});
    add({.id = "hotspot", .name = "hotspot", .title = trNoop("Hotspot"), .icon = "hotspot.svg",
         .iconColor = tint::green,
         .keywords = trNoop("tethering, share internet, access point, Wi-Fi, wireless"), .parentId = "network"});
    add({.id = "fonts", .title = trNoop("Fonts"), .icon = "fonts.svg", .iconColor = tint::orange,
         .keywords = trNoop("general font, fixed font, font size, text weight, bold, medium, anti-aliasing, hinting"), .parentId = "appearance"});
    add({.id = "icontheme", .title = trNoop("Icon Theme"), .icon = "icontheme.svg", .iconColor = tint::green,
         .keywords = trNoop("icons"), .parentId = "appearance"});
    add({.id = "cursortheme", .title = trNoop("Cursor Style"), .icon = "cursor.svg", .iconColor = tint::sky,
         .keywords = trNoop("cursor theme, cursor size, pointer"), .parentId = "appearance"});
    add({.id = "keyboardlayout", .title = trNoop("Keyboard Layout"), .icon = "keyboard.svg",
         .iconColor = tint::indigo, .keywords = trNoop("input source"), .parentId = "keyboard"});
    add({.id = "hotcorners", .name = "hotcorners", .title = trNoop("Hot Corners"), .icon = "dock.svg",
         .iconColor = tint::violet, .keywords = trNoop("screen corners, show desktop, show all windows"),
         .parentId = "dock"});
    add({.id = "shortcuts", .title = trNoop("Keyboard Shortcuts"), .icon = "keyboard.svg",
         .iconColor = tint::indigo, .keywords = trNoop("hotkeys, key bindings"), .parentId = "keyboard"});
    add({.id = "licenses", .name = "licenses", .title = trNoop("Open-Source Licenses"), .icon = "about.svg",
         .iconColor = tint::sky, .keywords = trNoop("license, copyright, source code, open source"),
         .parentId = "general"});
    return pages;
}

// The sidebar's sections, named by what their pages have in common. 1.2 and 1.3
// set the groups apart with nothing but a gap, so the column of twenty-odd tiles
// read as one long unrelated list and finding Wi-Fi meant knowing where the app
// had put it; a name above each run says what a user is looking at instead. The
// order is the Section enum's, so the first title is group 1.
static const std::vector<const char*>& kGroupTitlesRef()
{
    static const std::vector<const char*> titles = {
            trNoop("Network"), trNoop("Personalization"), trNoop("System"), trNoop("Privacy & Security"),
            trNoop("Input"),
    };
    return titles;
}

const std::vector<const char*>& groupTitles()
{
    return kGroupTitlesRef();
}

std::string groupTitle(int group)
{
    const std::vector<const char*>& titles = kGroupTitlesRef();
    if (group < 1 || group > int(titles.size()))
        return {};
    return tr(titles[size_t(group - 1)]);
}

struct Registration
{
    PageFactory create;
    AvailabilityFactory watchAvailability;
};

// Filled before main() by the pages' static registrations.
static std::map<std::string, Registration>& registrations()
{
    static std::map<std::string, Registration> map;
    return map;
}

PageRegistration::PageRegistration(const char* id, PageFactory create, AvailabilityFactory watchAvailability)
{
    registrations()[id] = {std::move(create), std::move(watchAvailability)};
}

const std::vector<PageInfo>& pages()
{
    static const std::vector<PageInfo> list = [] {
        std::vector<PageInfo> pages = makePages();
        for (PageInfo& page : pages) {
            const auto it = registrations().find(page.id);
            if (it == registrations().end())
                continue;
            page.create = it->second.create;
            page.watchAvailability = it->second.watchAvailability;
        }
        return pages;
    }();
    return list;
}

const PageInfo* findPage(const std::string& id)
{
    for (const PageInfo& page : pages()) {
        if (page.id == id)
            return &page;
    }
    return nullptr;
}

} // namespace settings
