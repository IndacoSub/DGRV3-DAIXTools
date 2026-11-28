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
		std::string Trim(std::string value) {
			auto const first = value.find_first_not_of(" \t\r\n");
			if (first == std::string::npos) return {};
			auto const last = value.find_last_not_of(" \t\r\n");
			return value.substr(first, last - first + 1);
		}

		std::string Lower(std::string value) {
			std::transform(value.begin(), value.end(), value.begin(),
				[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return value;
		}

		std::optional<bool> ReadBooleanOption(fsys::path const& config_file, std::string const& name) {
			std::ifstream input(config_file);
			if (!input) return std::nullopt;

			std::optional<bool> result;
			std::string line;
			while (std::getline(input, line)) {
				auto const equals = line.find('=');
				if (equals == std::string::npos || Lower(Trim(line.substr(0, equals))) != Lower(name)) continue;
				std::string const value = Lower(Trim(line.substr(equals + 1)));
				std::optional<bool> parsed;
				if (value == "true") parsed = true;
				else if (value == "false") parsed = false;
				if (!parsed || (result && *result != *parsed)) return std::nullopt;
				result = parsed;
			}
			return result;
		}

		bool ConfigMatchesPlatform(fsys::path const& config_file, Platform platform) {
			auto const use_switch = ReadBooleanOption(config_file, "UseSwitchConfiguration");
			auto const use_xbox = ReadBooleanOption(config_file, "UseXboxConfiguration");
			if (!use_switch || !use_xbox) {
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

	// RunTextTools()
	// Launches the TextTools pipeline (StackedBooks) for the selected platform.
	//
	// Steps:
	//   1. Determine which TextTools config folder to use
	//      - PC: ForDaily / ForDailyPrivate / TextInjector / TextRandomizer
	//      - Switch: TextInjectorForSwitch
	//      - Xbox: TextInjectorForXbox
	//
	//   2. Extract Tools.7z (or Tools_Linux.7z) into the working directory
	//   3. Copy the selected config folder into the working directory
	//   4. Run StackedBooks.exe (or ./StackedBooks)
	//
	// DAILY uses this to generate:
	//   • Baked text files
	//   • Logs
	//   • Translation output

	bool RunTextTools(fsys::path const& where, fsys::path const& current_dir, Platform const& p) {

		std::string const ConfigPath = TextConfigFor(where, p);
		fsys::path const config_dir = where / ConfigPath;
		if (!fsys::is_directory(config_dir)) {
			std::cerr << "TextTools configuration directory not found: " << config_dir << std::endl;
			return false;
		}

		std::cout << "Selected text config: " << (ConfigPath.length() > 0 ? ConfigPath : "Invalid Config") << std::endl;
		std::cout << std::endl;

		// Extract Tools.7z using 7za.exe (Windows) or /usr/bin/7za (Linux).

		fsys::path const _7zipa = where / EncryptString("TextTools") / EncryptString("7za.exe");
#ifdef _WIN32
		if (!fsys::exists(_7zipa)) {
			std::cout << "7za not found (" + _7zipa.string() + ") !" << std::endl;
			return false;
		}
#endif

#ifdef _WIN32
		std::string const tools_name = "Tools.7z";
#else
		std::string const tools_name = "Tools_Linux.7z";
#endif

		fsys::path const archive = where / EncryptString("TextTools") / tools_name;
		if (!fsys::is_regular_file(archive)) {
			std::cerr << "TextTools archive not found: " << archive << std::endl;
			return false;
		}
		std::string const _7zfile = archive.string();

#ifdef _WIN32
		std::string const _7zacall = "\"" + _7zipa.string() + "\"";
		std::string const _7zcommand = _7zacall + std::string{ " x " } + std::string{ "-mtc=off " } + "\"" + _7zfile + "\" -o\"" + current_dir.string() + "\" -aoa -y";
#else
		std::string const _7zacall = "7za";
		std::string const _7zcommand = _7zacall + " x -mtc=off \"" + _7zfile + "\" -o\"" + current_dir.string() + "\" -aoa -y";
#endif
		std::cout << "7z command: " << _7zcommand << std::endl;
		if (Common::executeBatch(_7zcommand.c_str(), current_dir) != 0) {
			std::cerr << "TextTools archive extraction failed: " << archive << std::endl;
			return false;
		}

		std::cout << "7z operation completed successfully!" << std::endl;

		// Copy the selected configuration folder into the working directory.

		fsys::copy(config_dir, current_dir, fsys::copy_options::recursive | fsys::copy_options::overwrite_existing);

		std::cout << "Configuration copied!" << std::endl;

		// Run StackedBooks (TextTools main executable).

#ifdef _WIN32
		std::string const ext = ".exe";
		std::string const before = "";
#else
		if (Common::executeBatch("chmod -R +x *", current_dir) != 0) return false;

		std::string const ext = "";
		std::string const before = "./";
#endif

		std::string const command = before + EncryptString("StackedBooks") + ext;

		fsys::path commandfs((current_dir / command));
		if (!fsys::exists(commandfs)) {
			std::cout << "Could not find any program to launch: " << commandfs.string() << std::endl;
			return false;
		}
		std::cout << "Running TextTools..." << std::endl;

		if (Common::executeBatch(command.c_str(), current_dir) != 0) {
			std::cerr << "StackedBooks exited with an error." << std::endl;
			return false;
		}

		std::cout << "Text OK" << std::endl;
		return true;
	}

	// RunImageTools()
	// Launches the ImageTools pipeline (Pianist) for the selected platform.
	//
	// Steps:
	//   1. Determine which ImageTools config folder to use
	//      - PC: ImageInjector
	//      - Switch: ImageInjectorForSwitch
	//      - Xbox: ImageInjectorForXbox
	//
	//   2. Extract Tools.7z (or Tools_Linux.7z)
	//   3. Copy the selected config folder
	//   4. Run Pianist.exe (or ./Pianist)
	//
	// DAILY uses this to generate:
	//   • ModifiedFiles-GFX
	//   • Distribute-GFX
	//   • SPC/AB patches for graphics


	bool RunImageTools(fsys::path const& where, fsys::path const& current_dir, Platform const& p) {

		std::string const ConfigPath = ImageConfigFor(p);
		fsys::path const config_dir = where / ConfigPath;
		if (!fsys::is_directory(config_dir)) {
			std::cerr << "ImageTools configuration directory not found: " << config_dir << std::endl;
			return false;
		}

		std::cout << "Selected config: " << (ConfigPath.length() > 0 ? ConfigPath : "Invalid Config") << std::endl;

		// Extract Tools.7z for ImageTools.

		fsys::path const _7zipa = where / EncryptString("ImageTools") / EncryptString("7za.exe");
#ifdef _WIN32
		if (!fsys::exists(_7zipa)) {
			std::cout << "7za not found!" << std::endl;
			return false;
		}
#endif

#ifdef _WIN32
		std::string const tools_name = "Tools.7z";
#else
		std::string const tools_name = "Tools_Linux.7z";
#endif

		fsys::path const archive = where / EncryptString("ImageTools") / tools_name;
		if (!fsys::is_regular_file(archive)) {
			std::cerr << "ImageTools archive not found: " << archive << std::endl;
			return false;
		}
		std::string const _7zfile = archive.string();

#ifdef _WIN32
		std::string const _7zacall = "\"" + _7zipa.string() + "\"";
		std::string const _7zcommand = _7zacall + std::string{ " x " } + std::string{ "-mtc=off " } + "\"" + _7zfile + "\" -o\"" + current_dir.string() + "\" -aoa -y";
#else
		std::string const _7zacall = "7za";
		std::string const _7zcommand = _7zacall + " x -mtc=off \"" + _7zfile + "\" -o\"" + current_dir.string() + "\" -aoa -y";
#endif

		std::cout << "7z command: " << _7zcommand << std::endl;
		if (Common::executeBatch(_7zcommand.c_str(), current_dir) != 0) {
			std::cerr << "ImageTools archive extraction failed: " << archive << std::endl;
			return false;
		}

		// Copy the selected ImageTools configuration.

		fsys::copy(config_dir, current_dir, fsys::copy_options::recursive | fsys::copy_options::overwrite_existing);

		// Run Pianist (ImageTools orchestrator).

#ifdef _WIN32
		std::string const ext = ".exe";
		std::string const before = "";
#else
		if (Common::executeBatch("chmod -R +x *", current_dir) != 0) return false;

		std::string const ext = "";
		std::string const before = "./";
#endif

		std::string const command = before + EncryptString("Pianist") + ext;

		if (!fsys::exists((current_dir / command))) {
			std::cout << "Could not find any program to launch: " << command << std::endl;
			return false;
		}

		if (Common::executeBatch(command.c_str(), current_dir) != 0) {
			std::cerr << "Pianist exited with an error." << std::endl;
			return false;
		}

		std::cout << "Images OK" << std::endl;

		return true;
	}

	// RunFontTools()
	// Launches the FontTools pipeline (Monokuma) for the selected platform.
	//
	// Notes:
	//   • Only PC and Xbox are supported.
	//   • Switch is explicitly unsupported.
	//   • ConfigPath is optional; DAILY normally runs FontTools without a config.
	//
	// Steps:
	//   1. Extract Tools.7z (or Tools_Linux.7z)
	//   2. Copy the selected config folder (if any)
	//   3. Run Monokuma.exe (or ./Monokuma)
	//
	// DAILY uses this to generate:
	//   • ModifiedFiles-Font
	//   • Distribute-Font
	//   • Updated gr_font.7z inside the configured base-content repository

	bool RunFontTools(fsys::path const& where, fsys::path const& current_dir, Platform const& p,
		std::string const& repo_owner, std::string const& base_repo_name) {

		std::string ConfigPath = specific_font_config;

		if (ConfigPath.empty()) {
			switch (p) {
			case Platform::PC:
				//ConfigPath = "FontTools";
				break;
			case Platform::Xbox:
				//ConfigPath = "FontTools";
				break;
			case Platform::Switch:
			default:
				std::cout << "Font tools incompatible" << std::endl;
				// Font tools incompatible
				return false;
			}
		}
		fsys::path const dgrv3_base = current_dir / base_repo_name / "base_spc";
		if (!fsys::is_directory(dgrv3_base)) {
			fsys::path const dgrv3_repo = current_dir / base_repo_name;
			if (fsys::exists(dgrv3_repo)) {
				std::cerr << "FontTools found an incomplete base asset checkout; expected files at: " << dgrv3_base << std::endl;
				return false;
			}
			std::string const dgrv3_url = VGitUtils::GetActualRepoURL(repo_owner, base_repo_name);
			std::string const clone_command = "git clone --recursive \"" + dgrv3_url + "\" \"" + dgrv3_repo.string() + "\"";
			if (System::ExecuteCD(current_dir.string(), clone_command) != 0 || !fsys::is_directory(dgrv3_base)) {
				std::cerr << "Could not prepare the base SPC files required by FontTools: " << dgrv3_base << std::endl;
				return false;
			}
		}
		if (!fsys::is_regular_file(dgrv3_base / "gr_font.7z")) {
			std::cerr << "FontTools is missing the base gr_font.7z archive: " << (dgrv3_base / "gr_font.7z") << std::endl;
			return false;
		}
		if (!ConfigPath.empty() && !fsys::is_directory(where / ConfigPath)) {
			std::cerr << "FontTools configuration directory not found: " << (where / ConfigPath) << std::endl;
			return false;
		}

		std::cout << "Selected config: " << (ConfigPath.length() > 0 ? ConfigPath : "Invalid Config") << std::endl;

		// Extract Tools.7z for FontTools.

		fsys::path const _7zipa = where / EncryptString("FontTools") / EncryptString("7za.exe");
#ifdef _WIN32
		if (!fsys::exists(_7zipa)) {
			std::cout << "7za not found!" << std::endl;
			return false;
		}
#endif

#ifdef _WIN32
		std::string const tools_name = "Tools.7z";
#else
		std::string const tools_name = "Tools_Linux.7z";
#endif

		fsys::path const archive = where / EncryptString("FontTools") / tools_name;
		if (!fsys::is_regular_file(archive)) {
			std::cerr << "FontTools archive not found: " << archive << std::endl;
			return false;
		}
		std::string const _7zfile = archive.string();

#ifdef _WIN32
		std::string const _7zacall = "\"" + _7zipa.string() + "\"";
		std::string const _7zcommand = _7zacall + std::string{ " x " } + std::string{ "-mtc=off " } + "\"" + _7zfile + "\" -o\"" + current_dir.string() + "\" -aoa -y";
#else
		std::string const _7zacall = "7za";
		std::string const _7zcommand = _7zacall + " x -mtc=off \"" + _7zfile + "\" -o\"" + current_dir.string() + "\" -aoa -y";
#endif

		std::cout << "7z command: " << _7zcommand << std::endl;
		if (Common::executeBatch(_7zcommand.c_str(), current_dir) != 0) {
			std::cerr << "FontTools archive extraction failed: " << archive << std::endl;
			return false;
		}

		// Copy risky config folder (if provided).

		std::cout << "Attempting risky copy" << std::endl;

		if (!ConfigPath.empty()) {
			fsys::copy(where / ConfigPath, current_dir, fsys::copy_options::recursive | fsys::copy_options::overwrite_existing);
		}

		// Run Monokuma (FontTools orchestrator).

#ifdef _WIN32
		std::string const ext = ".exe";
		std::string const before = "";
#else
		if (Common::executeBatch("chmod -R +x *", current_dir) != 0) return false;

		std::string const ext = "";
		std::string const before = "./";
#endif

		std::string const command = before + EncryptString("Monokuma") + ext;

		if (!fsys::is_regular_file(current_dir / command)) {
			std::cout << "Could not find any program to launch!" << std::endl;
			return false;
		}

		std::string const command_with_config = command + " --base-repo \"" + base_repo_name + "\"";
		if (Common::executeBatch(command_with_config.c_str(), current_dir) != 0) {
			std::cerr << "Monokuma exited with an error." << std::endl;
			return false;
		}

		std::cout << "Font OK" << std::endl;

		return true;
	}
}
