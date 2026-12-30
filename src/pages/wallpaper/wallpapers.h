// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <string>
#include <vector>

namespace settings::wallpapers {

// One of the shipped wallpaper designs, in both of its halves. The appearance service answers with
// these; a design is one wallpaper drawn twice, not two wallpapers.
struct Design {
    std::string id;
    std::string light;
    std::string dark;
};

// The images under backgrounds/cutefishos in the system's data directories, as the grid should show
// them: one tile per shipped design - the half for the tone the desktop is in - and then the
// photographs and anything else, with a design's two files no longer offered as two more pictures.
std::vector<std::string> system(const std::vector<Design>& designs, bool darkMode);

// The fold above, with the scanned file list handed in. Separated because it is the part with a
// decision in it: which half a person sees, and which files therefore never appear.
std::vector<std::string> designTiles(const std::vector<std::string>& files,
                                     const std::vector<Design>& designs, bool darkMode);
// Sorted by file name, not by path: a wallpaper library may hold
// subdirectories, and what is read in the grid is the name.
void sortByFileName(std::vector<std::string>& paths);
// The folder's own name, as a section title.
std::string folderTitle(const std::string& folder);

} // namespace settings::wallpapers
