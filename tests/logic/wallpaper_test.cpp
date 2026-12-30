// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "pages/wallpaper/wallpapers.h"

using namespace settings;

namespace {

const std::vector<wallpapers::Design> designs = {
        {"night-bloom", "/usr/share/backgrounds/cutefishos/night-bloom-light.png",
         "/usr/share/backgrounds/cutefishos/night-bloom-dark.png"},
        {"quiet-centre", "/usr/share/backgrounds/cutefishos/quiet-centre-light.png",
         "/usr/share/backgrounds/cutefishos/quiet-centre-dark.png"},
};

const std::vector<std::string> scanned = {
        "/usr/share/backgrounds/cutefishos/default.jpg",
        "/usr/share/backgrounds/cutefishos/night-bloom-dark.png",
        "/usr/share/backgrounds/cutefishos/night-bloom-light.png",
        "/usr/share/backgrounds/cutefishos/quiet-centre-light.png",
        "/usr/share/backgrounds/cutefishos/quiet-centre-dark.png",
        "/usr/share/backgrounds/cutefishos/wallpaper-2.jpg",
};

} // namespace

// A shipped design is one wallpaper drawn twice. The grid has to say that: one tile, the half the
// desktop is in, and neither file offered again further down the list as if it were a different
// picture someone could pick.
TEST(Wallpapers, OneTilePerDesignInCurrentTone)
{
    const std::vector<std::string> light = wallpapers::designTiles(scanned, designs, false);
    EXPECT_EQ(light, (std::vector<std::string>{
                             "/usr/share/backgrounds/cutefishos/night-bloom-light.png",
                             "/usr/share/backgrounds/cutefishos/quiet-centre-light.png",
                             "/usr/share/backgrounds/cutefishos/default.jpg",
                             "/usr/share/backgrounds/cutefishos/wallpaper-2.jpg"}));

    const std::vector<std::string> dark = wallpapers::designTiles(scanned, designs, true);
    EXPECT_EQ(dark, (std::vector<std::string>{
                             "/usr/share/backgrounds/cutefishos/night-bloom-dark.png",
                             "/usr/share/backgrounds/cutefishos/quiet-centre-dark.png",
                             "/usr/share/backgrounds/cutefishos/default.jpg",
                             "/usr/share/backgrounds/cutefishos/wallpaper-2.jpg"}));

    // The photographs keep their order and the designs lead, so switching tone moves the first two
    // tiles and nothing else.
    EXPECT_EQ(light.back(), dark.back());
}

TEST(Wallpapers, ADesignWithOnlyOneHalfInstalledStillShows)
{
    // An install that lost one file must not lose the wallpaper as well. The half that is there goes
    // up, and the missing one is not offered.
    const std::vector<std::string> broken = {"/a/night-bloom-dark.png", "/a/plain.jpg"};
    EXPECT_EQ(wallpapers::designTiles(broken, designs, false),
              (std::vector<std::string>{"/a/night-bloom-dark.png", "/a/plain.jpg"}));
}

TEST(Wallpapers, ADesignNothingWasFoundForIsNotOffered)
{
    const std::vector<std::string> onlyPhotos = {"/a/default.jpg"};
    EXPECT_EQ(wallpapers::designTiles(onlyPhotos, designs, true), onlyPhotos);
}

TEST(Wallpapers, WithoutDesignsTheListIsTheScan)
{
    EXPECT_EQ(wallpapers::designTiles(scanned, {}, false), scanned);
}

TEST(Wallpapers, SortByFileNameWithNumbersByValue)
{
    std::vector<std::string> paths{"/a/b/img10.jpg", "/a/img2.jpg", "/c/Img1.png", "/b/img2.jpg"};
    wallpapers::sortByFileName(paths);
    EXPECT_EQ(paths, (std::vector<std::string>{"/c/Img1.png", "/a/img2.jpg", "/b/img2.jpg", "/a/b/img10.jpg"}));
    EXPECT_EQ(wallpapers::folderTitle("/home/user/Pictures/"), "Pictures");
    EXPECT_EQ(wallpapers::folderTitle("/srv/walls"), "walls");
}
