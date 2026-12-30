// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "pages/wallpaper/wallpapers.h"

#include <algorithm>
#include <filesystem>
#include <memory>

#include <unicode/ucol.h>

#include "base/paths.h"
#include "base/strings.h"

namespace fs = std::filesystem;

namespace settings::wallpapers {

static bool isImage(const fs::path& path)
{
    const std::string extension = cutefish::base::strings::toAsciiLower(path.extension().string());
    for (const char* known : {".jpg", ".jpeg", ".png", ".webp", ".bmp", ".tif", ".tiff", ".avif"}) {
        if (extension == known)
            return true;
    }
    return false;
}

// Hidden files and directories are left out, as Qt's directory listings do.
static void collect(const fs::path& directory, std::vector<std::string>& out)
{
    std::error_code error;
    fs::recursive_directory_iterator it(directory, error);
    for (; !error && it != fs::recursive_directory_iterator(); it.increment(error)) {
        const fs::path& path = it->path();
        if (path.filename().string().starts_with(".")) {
            if (it->is_directory(error))
                it.disable_recursion_pending();
            continue;
        }
        if (it->is_regular_file(error) && isImage(path))
            out.push_back(path.string());
    }
}

std::vector<std::string> designTiles(const std::vector<std::string>& files,
                                     const std::vector<Design>& designs, bool darkMode)
{
    // A design's two files are one wallpaper. Show it once, as the half the current tone calls for,
    // and leave the other file out of the list so it cannot be picked as a separate picture - which
    // is the mistake that would make the grid disagree with what the desktop then does.
    std::vector<std::string> result;
    std::vector<std::string> claimed;
    for (const Design& design : designs) {
        const std::string& wanted = darkMode ? design.dark : design.light;
        const std::string& other = darkMode ? design.light : design.dark;
        const bool wantedHere = std::find(files.begin(), files.end(), wanted) != files.end();
        const std::string& tile = wantedHere ? wanted : other;
        if (std::find(files.begin(), files.end(), tile) == files.end())
            continue;
        result.push_back(tile);
        claimed.push_back(wanted);
        claimed.push_back(other);
    }

    for (const std::string& path : files) {
        if (std::find(claimed.begin(), claimed.end(), path) == claimed.end())
            result.push_back(path);
    }
    return result;
}

std::vector<std::string> system(const std::vector<Design>& designs, bool darkMode)
{
    const std::string userData = fs::path(cutefish::base::paths::dataHome()).lexically_normal().string();
    std::vector<std::string> result;
    for (const std::string& dataPath : cutefish::base::paths::dataDirectories()) {
        if (fs::path(dataPath).lexically_normal().string() == userData)
            continue;
        const fs::path directory = fs::path(dataPath) / "backgrounds/cutefishos";
        std::error_code error;
        if (fs::is_directory(directory, error))
            collect(directory, result);
    }
    std::vector<std::string> unique;
    for (std::string& path : result) {
        if (std::find(unique.begin(), unique.end(), path) == unique.end())
            unique.push_back(std::move(path));
    }
    sortByFileName(unique);
    return designTiles(unique, designs, darkMode);
}

void sortByFileName(std::vector<std::string>& paths)
{
    // Numbers by value and case ignored, in the user's language.
    UErrorCode status = U_ZERO_ERROR;
    std::unique_ptr<UCollator, decltype(&ucol_close)> collator(ucol_open(nullptr, &status), ucol_close);
    if (U_FAILURE(status)) {
        std::sort(paths.begin(), paths.end());
        return;
    }
    ucol_setStrength(collator.get(), UCOL_SECONDARY);
    ucol_setAttribute(collator.get(), UCOL_NUMERIC_COLLATION, UCOL_ON, &status);
    std::stable_sort(paths.begin(), paths.end(), [&collator](const std::string& lhs, const std::string& rhs) {
        const std::string a = fs::path(lhs).filename().string();
        const std::string b = fs::path(rhs).filename().string();
        UErrorCode error = U_ZERO_ERROR;
        const UCollationResult order =
                ucol_strcollUTF8(collator.get(), a.data(), int32_t(a.size()), b.data(), int32_t(b.size()), &error);
        return order != UCOL_EQUAL ? order == UCOL_LESS : lhs < rhs;
    });
}

std::string folderTitle(const std::string& folder)
{
    std::string path = folder;
    while (!path.empty() && path.back() == '/')
        path.pop_back();
    const size_t slash = path.rfind('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

} // namespace settings::wallpapers
