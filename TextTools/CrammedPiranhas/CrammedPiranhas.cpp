// Team DAIX, 2026
// CRAMMEDPIRANHAS
//
// The majority of this code was written between 2020 and 2022
//
// This tool's purpose is to:
// 1. Extract all SPC-related archives for the selected platform (PC / Switch / Xbox)
// 2. Unpack additional assets such as fonts, STX tools, and SPCTool
// 3. Handle a second-stage extraction mode ("part2") for distributing base SPCs
//
// It relies on 7za for all archive operations.

#include <iostream>
#include <string>
#include <cstring>
#include <filesystem>
#include <thread>
#include <chrono>
#include <sstream>
#include <fstream>
#include <map>

#ifdef _WIN32
#include <Windows.h>
#endif

#include "../Common/Common.h"
#include "../Common/Config.h"
#include "../../Shared/Archive.h"

int main(int argc, char* argv[]) {

	bool part2 = false;

	std::vector<std::string> args(argv, argv + argc);

	if (std::any_of(args.begin(), args.end(), [](std::string const& arg) -> bool {return Common::StringContains(arg, "part2"); })) {
		// The program is being used again, this time with the part2 argument
		part2 = true;
	}

	std::filesystem::path const current_dir = std::filesystem::current_path();
	std::filesystem::path const configfile = current_dir / "TextConfig.config";

	LOG("Reading config", HERE, "CrammedPiranhas");
	Configuration::ReadConfig(configfile);
	Configuration::ViewDebugCurrentConfig();
	LOG("Done reading config", HERE, "CrammedPiranhas");

	bool static constexpr UseNewSTXTool = true;

	std::string const repo = Cloud::text_repo_name;

	std::filesystem::path const dgrv3path = current_dir / repo;
	std::filesystem::path const where = (dgrv3path / EncryptString("base_spc"));

	if (!std::filesystem::exists(dgrv3path)) {
		LOG("ERROR: Repo folder not found: " + dgrv3path.string(), HERE, "CrammedPiranhas");
		return -1;
	}
	if (!std::filesystem::exists(where)) {
		LOG("ERROR: base_spc folder not found: " + where.string(), HERE, "CrammedPiranhas");
		return -1;
	}

	bool const switch_config = Configuration::ConfigMap["UseSwitchConfiguration"];
	auto const base_archive = where / (switch_config ? "danganronpa_spc_switch.7z"
		: Configuration::ConfigMap["UseXboxConfiguration"] ? "danganronpa_spc_xbox.7z"
		: "danganronpa_spc_legacy.7z");
	auto const seven_zip = DAIXArchive::SevenZipExecutable(where);

	auto const extract = [&](std::filesystem::path const& archive, std::filesystem::path const& destination) {
		if (std::filesystem::is_regular_file(archive) && DAIXArchive::Extract(seven_zip, archive, destination) == 0) {
			return true;
		}
		LOG("ERROR: Extraction failed for " + archive.string(), HERE, "CrammedPiranhas");
		return false;
	};
	auto const extract_if_present = [&](std::filesystem::path const& archive, std::filesystem::path const& destination) {
		return !std::filesystem::exists(archive) || extract(archive, destination);
	};

	if (part2) {
		auto const distribution = current_dir / "Distribute";
		std::filesystem::create_directory(distribution);
		if ((switch_config && !extract(where / "i18n_switch.7z", distribution)) ||
			!extract(base_archive, distribution) ||
			!extract(where / "trial_french.7z", where / "trial_french_extracted") ||
			!extract(where / "trial_english.7z", where / "trial_english_extracted")) return -1;
		return EXIT_SUCCESS;
	}

	LOG("Extracting archives...", HERE, "CrammedPiranhas");
	auto const stx_archive = where / DAIXArchive::PlatformArchiveName(UseNewSTXTool ? "NewSTXTool" : "STXTool");
	auto const spc_archive = where / DAIXArchive::PlatformArchiveName("SPCTool");
	if (!extract_if_present(base_archive, where) ||
		!extract_if_present(where / "gr_font.7z", where) ||
		!extract_if_present(stx_archive, current_dir) ||
		!extract_if_present(spc_archive, current_dir) ||
		(switch_config && !extract_if_present(where / "i18n_switch.7z", current_dir))) return -1;

#ifndef _WIN32
	Common::executeBatch("chmod -R +x *");
#endif
	Common::WaitExit();
}
