// Team DAIX, 2026
// IMAGETOOLS — CONFIGURATION

// The majority of this code was written between 2020 and 2022
//
// This header defines ImageTools' default configuration flags and reads
// ImageConfig.config values that control platform selection, on-demand files,
// alternate assets, and compilation behavior.

#pragma once

#include <string>
#include <map>
#include <filesystem>

#include "Common.h"
#include "../../Shared/Config.h"

#define MP(x, y) std::make_pair(x, y)

namespace Configuration {

	template<typename T1, typename T2>
	using MapType = std::map<T1, T2>;

	// String, Default
	// Global configuration flags shared across all ImageTools programs.
	// Values are loaded from *.config files and override these defaults.

	inline MapType<std::string, bool> ConfigMap{

		MP("FileOnDemand",				true),
		MP("UseSwitchConfiguration",	false),
		MP("UseXboxConfiguration",		false),

		/* MAID */

		MP("UseALTs", false),
		MP("MultithreadedCompilation", true),
	};

	inline void ReadConfig(std::filesystem::path const& config_file) {
		SharedConfig::ReadToolConfig(config_file, ConfigMap, [](std::string const& message) {
			LOG(message, HERE, "Common");
		});
	}

	inline void ViewDebugCurrentConfig() {
		SharedConfig::ViewOptions(ConfigMap, [](std::string const& message) {
			LOG(message, HERE, "Common");
		});
	}
}
