#pragma once

// Team DAIX, 2026
// V3DAILYMANAGER — TOOL PROCESS INTERFACE
//
// This header declares platform-specific launchers for TextTools, ImageTools,
// and FontTools, plus validation for the tool configurations those programs
// consume.

#include <filesystem>
#include <vector>

#include "common.h"

namespace Process {

	bool RunTextTools(fsys::path const& where, fsys::path const& current_dir, Platform const& p);
	bool RunImageTools(fsys::path const& where, fsys::path const& current_dir, Platform const& p);
	bool RunFontTools(fsys::path const& where, fsys::path const& current_dir, Platform const& p,
		std::string const& repo_owner, std::string const& base_repo_name);
	bool ValidatePlatformConfigurations(fsys::path const& tools_repo, std::vector<Platform> const& platforms);
	std::string GetPlatformName(Platform const& p);
}
