// SPDX-License-Identifier: GPL-3.0-or-later
// The Suits page (suits_page.cpp): swimsuits made from the player's own Dead or Alive Xtreme Beach Volleyball disc.
#pragma once

#include "launcher.h"

#include <filesystem>
#include <string>
#include <vector>

// Whether the program that makes them is beside the launcher (not on Android, nor in a build without it)
bool SuitsAvailable();
void SuitsPage(launcher::PageContext &page);
void SuitsDrop(launcher::PageContext &page, const char *path);
bool SuitsBusy();
// What Play adds once suits are made. `guests`: the guests' root.olk the game gets, or "". The suits' own file has the
// guests in it, so it is made again here (some seconds) when they were built, rebuilt or removed since.
std::vector<std::string> SuitsArguments(const std::filesystem::path &folder, const std::string &game_file, const std::string &guests);
