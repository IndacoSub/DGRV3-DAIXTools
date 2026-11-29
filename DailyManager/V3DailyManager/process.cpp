// Team DAIX, 2026
// V3DAILYMANAGER — PROCESS EXECUTION HELPERS
//
// The majority of this code was written between 2020 and 2022
//
// This file contains helper functions used by V3DailyManager to run external
// toolchains (TextTools, ImageTools, FontTools) for daily automated builds.
//
// DAILY does not compile anything itself — it simply launches the correct
// external executables depending on the selected platform and configuration.
//
// ---------------------------------------------------------------------------
// ABOUT THE CONFIGURED TOOL REPOSITORY
// ---------------------------------------------------------------------------
// The repository name is read from Shared/Cloud.h and cloned by V3DailyManager
// at runtime. It contains toolchain folders and configuration folders
// required to run TextTools, ImageTools, and FontTools.
//
// IMPORTANT STRUCTURE NOTE:
//   • The folders *TextTools/*, *ImageTools/*, and *FontTools/*
//     DO NOT contain configuration files.
//     They only contain:
//         - Tools.7z / Tools_Linux.7z
//         - 7za.exe
//         - optional unpackers (V3TextUnpacker.exe, etc. which DAILY ignores)
//
//   • ALL configuration folders live OUTSIDE those tool folders, e.g.:
//         - ForDaily/
//         - ForDailyPrivate/
//         - TextInjector/
//         - TextInjectorForSwitch/
//         - TextInjectorForXbox/
//         - TextInjectorRelease/
//         - TextCrazy/
//         - TextRandomizer/
//		   - TextRandomizerDumb/
//         - TextRandomizerDumbAll/
//         - ImageInjector/
//         - ImageInjectorForSwitch/
//         - ImageInjectorForXbox/
//         - ImageInjectorNoMultithread/
//
//     These folders contain the actual *.config files used by DAILY.
//
// Process.cpp intentionally avoids searching for configs inside
// TextTools/ImageTools/FontTools because those folders contain ONLY the tool
// archives, not configuration data.
//
// ---------------------------------------------------------------------------
//
// These helpers provide:
//   • Platform → string conversion (GetPlatformName)
//   • Execution wrappers for:
//         - TextTools (StackedBooks)
//         - ImageTools (Pianist)
//         - FontTools (Monokuma)
//
// Each function:
//   • Locates the correct tool folder inside the configured tool repository
//   • Extracts Tools.7z into the working directory
//   • Copies the selected configuration folder (never from TextTools/ImageTools/FontTools)
//   • Runs the appropriate executable
//
// DAILY uses these helpers to perform multi‑platform builds cleanly and
// consistently.


#include "process.h"

#include "../../Shared/Config.h"
#include "../../Shared/Archive.h"
#include "common.h"
#include "vgit_utils.h"

#include <iostream>
#include <stdexcept>
#include <algorithm>
#include <cctype>
#include <fstream>
#include <optional>
#include <sstream>

namespace Process {
	namespace {
		bool ConfigMatchesPlatform(fsys::path const& config_file, Platform platform) {
			std::ifstream input(config_file);
			if (!input) {
				std::cerr << "Could not open configuration " << config_file << "." << std::endl;
				return false;
			}
			auto const options = SharedConfig::ReadOptions(input);
			if (input.bad() || !input.eof()) {
				std::cerr << "Could not read configuration " << config_file << " completely." << std::endl;
				return false;
			}
			auto const use_switch = options.GetBoolean("UseSwitchConfiguration");
			auto const use_xbox = options.GetBoolean("UseXboxConfiguration");
			if (!use_switch.has_value() || !use_xbox.has_value()) {
				std::cerr << "Configuration is missing valid UseSwitchConfiguration/UseXboxConfiguration values: "
					<< config_file << std::endl;
				return false;
			}
			bool const expected_switch = platform == Platform::Switch;
			bool const expected_xbox = platform == Platform::Xbox;
			if (*use_switch != expected_switch || *use_xbox != expected_xbox) {
				std::cerr << "Configuration " << config_file << " does not match platform "
					<< GetPlatformName(platform) << "." << std::endl;
				return false;
			}
			return true;
		}

		bool IsConfigDirectoryName(std::string const& value) {
			fsys::path const path(value);
			return !value.empty() && !path.is_absolute() && path.filename() == path &&
				value != "." && value != "..";
		}

		bool ValidateToolConfiguration(fsys::path const& tools_repo, std::string const& config_name,
			char const* filename, Platform platform) {
			if (!IsConfigDirectoryName(config_name)) {
				std::cerr << "Invalid configuration directory name for " << filename << ": " << config_name << std::endl;
				return false;
			}
			fsys::path const config = tools_repo / config_name / filename;
			if (!fsys::is_regular_file(config)) {
				std::cerr << "Configuration file missing or not a regular file for " << GetPlatformName(platform)
					<< " at \"" << config.string() << "\"." << std::endl;
				return false;
			}
			return ConfigMatchesPlatform(config, platform);
		}

		std::string TextConfigFor(fsys::path const& tools_repo, Platform platform) {
			if (!specific_text_config.empty()) {
				if (platform == Platform::PC && specific_text_config == "TextInjectorForRelease" &&
					!fsys::exists(tools_repo / specific_text_config) &&
					fsys::is_regular_file(tools_repo / "TextInjectorRelease" / "TextConfig.config")) {
					return "TextInjectorRelease";
				}
				return specific_text_config;
			}
			switch (platform) {
			case Platform::PC: return use_private_daily_names ? "ForDailyPrivate" : "ForDaily";
			case Platform::Switch: return "TextInjectorForSwitch";
			case Platform::Xbox: return "TextInjectorForXbox";
			default: return {};
			}
		}

		std::string ImageConfigFor(Platform platform) {
			if (!specific_gfx_config.empty()) return specific_gfx_config;
			switch (platform) {
			case Platform::PC: return "ImageInjector";
			case Platform::Switch: return "ImageInjectorForSwitch";
			case Platform::Xbox: return "ImageInjectorForXbox";
			default: return {};
			}
		}
	}

	bool ValidatePlatformConfigurations(fsys::path const& tools_repo, std::vector<Platform> const& platforms) {
		for (auto const platform : platforms) {
			if (!no_text && !ValidateToolConfiguration(tools_repo, TextConfigFor(tools_repo, platform),
				"TextConfig.config", platform)) {
				return false;
			}
			if (!no_gfx && !ValidateToolConfiguration(tools_repo, ImageConfigFor(platform),
				"ImageConfig.config", platform)) {
				return false;
			}
			if (!no_font && platform != Platform::Switch && !specific_font_config.empty()) {
				if (!IsConfigDirectoryName(specific_font_config) || !fsys::is_directory(tools_repo / specific_font_config)) {
					std::cerr << "Font configuration directory not found or invalid: "
						<< (tools_repo / specific_font_config) << std::endl;
					return false;
				}
			}
		}
		return true;
	}

	// GetPlatformName()
	// Converts a Platform enum value into a human‑readable string.
	//
	// DAILY uses this for:
	//   • Logging
	//   • Status messages
	//   • README updates
	//
	// Unsupported platforms return "Unknown".

	std::string GetPlatformName(Platform const& p) {

		switch (p) {
		case Platform::None:
			return "None";
		case Platform::PC:
			// Steam
			return "PC";
		case Platform::Switch:
			return "Switch";
		case Platform::Xbox:
			return "Xbox";
		case Platform::PSVita:
			return "PSVita";
		case Platform::PS4:
			return "PS4";
		case Platform::Android:
			return "Android";
		case Platform::iOS:
			return "iOS";
		case Platform::Num:
		default:
			return "Unknown";
		}
	}

	namespace {
		bool RunBundle(fsys::path const& tools_repo, fsys::path const& staging,
			std::string const& tool, std::string const& config_name, std::string const& entry,
			std::vector<std::string> const& arguments = {}) {
			if (!config_name.empty() && (!IsConfigDirectoryName(config_name) ||
				!fsys::is_directory(tools_repo / config_name))) {
				std::cerr << tool << " configuration directory not found or invalid: " << config_name << std::endl;
				return false;
			}
			if (!config_name.empty()) std::cout << "Selected " << tool << " configuration: " << config_name << std::endl;

			auto const bundle = tools_repo / tool;
			auto const archive = bundle / DAIXArchive::PlatformArchiveName("Tools");
			if (!fsys::is_regular_file(archive)) {
				std::cerr << tool << " archive not found: " << archive << std::endl;
				return false;
			}
			DAIXProcess::Options options;
			options.working_directory = staging;
			auto const seven_zip = DAIXArchive::SevenZipExecutable(bundle);
			if (DAIXArchive::Extract(seven_zip, archive, staging, {"-mtc=off", "-aoa", "-y"}, options) != 0) {
				std::cerr << tool << " archive extraction failed: " << archive << std::endl;
				return false;
			}

			std::error_code error;
			if (!config_name.empty() && !DAIXFiles::CopyDirectory(tools_repo / config_name, staging, error)) {
				std::cerr << tool << " configuration copy failed: " << error.message() << std::endl;
				return false;
			}
#ifndef _WIN32
			if (Common::executeBatch("chmod -R +x *", staging) != 0) return false;
#endif
			auto const executable = staging / DAIXProcess::ExecutableName(entry);
			if (!fsys::is_regular_file(executable)) {
				std::cerr << "Could not find program: " << executable << std::endl;
				return false;
			}
			int const status = DAIXProcess::RunProgram(executable, arguments, options);
			if (status != 0) {
				std::cerr << entry << " exited with status " << status << "." << std::endl;
				return false;
			}
			std::cout << tool << " OK" << std::endl;
			return true;
		}
	}

	bool RunTextTools(fsys::path const& where, fsys::path const& current_dir, Platform const& p) {
		auto const config = TextConfigFor(where, p);
		return !config.empty() && RunBundle(where, current_dir, "TextTools", config, "StackedBooks");
	}

	bool RunImageTools(fsys::path const& where, fsys::path const& current_dir, Platform const& p) {
		auto const config = ImageConfigFor(p);
		return !config.empty() && RunBundle(where, current_dir, "ImageTools", config, "Pianist");
	}

	bool RunFontTools(fsys::path const& where, fsys::path const& current_dir, Platform const& p,
		std::string const& repo_owner, std::string const& base_repo_name) {
		if (specific_font_config.empty() && p != Platform::PC && p != Platform::Xbox) {
			std::cerr << "Font tools incompatible" << std::endl;
			return false;
		}

		auto const base_checkout = current_dir / base_repo_name;
		auto const base_assets = base_checkout / "base_spc";
		if (!fsys::is_directory(base_assets)) {
			if (fsys::exists(base_checkout)) {
				std::cerr << "FontTools found an incomplete base asset checkout at " << base_checkout << std::endl;
				return false;
			}
			auto const url = VGitUtils::GetActualRepoURL(repo_owner, base_repo_name);
			if (!VGit::CloneRepositoryMain(url, current_dir, base_checkout) || !fsys::is_directory(base_assets)) {
				std::cerr << "Could not prepare the base SPC files required by FontTools: " << base_assets << std::endl;
				return false;
			}
		}
		if (!fsys::is_regular_file(base_assets / "gr_font.7z")) {
			std::cerr << "FontTools is missing the base archive: " << (base_assets / "gr_font.7z") << std::endl;
			return false;
		}

		return RunBundle(where, current_dir, "FontTools", specific_font_config, "Monokuma", {"--base-repo", base_repo_name});
	}
}
