// Team DAIX, 2026
// TEXTTOOLS — CONFIGURATION

// The majority of this code was written between 2020 and 2022
//
// This header defines TextTools' default options and parses TextConfig.config
// values used for platform filtering, variable handling, randomization, file
// selection, and word-counting behavior.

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
	inline MapType<std::string, bool> ConfigMap{

		/* PLATFORM */

		MP("UseSwitchConfiguration",	false),
		MP("UseXboxConfiguration",		false),

		/* CLONING */

		// Why is this false by default?
		MP("CloneBetas",				false),

		/* CHARACTERS */

		// A.K.A. Compile for the Switch(/eventually others) version
		MP("ReplaceBlacklistedChars",	false),

		/* VARIABLES */

		// DEPRECATED (Default: true) - Should we use our terminology or not?
		MP("UseIceConvention",			true),
		
		MP("DoCheckVariables",			true),
		MP("DoSwapNames",				false),
		MP("DoRemoveSignals",			false),
		MP("DoReplaceEmpty",			true),

		/* FILES */

		// Only ones with different hashes, or all files?
		MP("CheckAllFiles",				false),

		/* RANDOMIZATION */

		MP("DoRandomize",				false),
		MP("SmartRandomization",		false),

		/* UTILITY */

		MP("DoCountWords",				false),

		/* BAKED */

		// ex. to use with RPG Maker(?)
		MP("NoCLTInBaked",				false),
		// ex. if we want DGRV3-Daily to contain <PLATFORM=x>
		// to allow people to compile for their own preferred platform
		MP("NoPlatformInBaked",			false),
	};

	enum class Platform {
		PC,
		SWITCH,
		XBOX,
		NUM,
	};

	inline Platform CurrentPlatform{};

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
