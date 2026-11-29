// Team DAIX, 2026
// MAID — MASTER IMAGE COMPILATION DISPATCHER

// The majority of this code was written between 2020 and 2022

// This tool's purpose is:
// Maid is the central dispatcher for ImageTools. It reads configuration flags,
// selects the correct graphics repository and base folder, and invokes the
// appropriate compilation pipeline:
//
//   • PC/Xbox → compile_pc.cpp (PNG → SRD → SPC workflow)
//   • Switch/Unity → compile_console.cpp (PNG/TGA → AssetBundle/sharedassets workflow)
//
// Orchestrates platform selection, resolves the asset download source, and forwards
// execution to the correct subsystem. It is the entry point for all image compilation
// tasks in ImageTools.

#include <iostream>
#include <string>
#include <fstream>
#include <vector>
#include <array>
#include <algorithm>
#include <filesystem>
#include <utility>
#include <sstream>
#include <tuple>
#include <thread>
#include <regex>
#include <map>

#ifdef _WIN32
#include <Windows.h>
#endif

#include "Maid.h"
#include "compile_pc.h"
#include "compile_console.h"

#include "../Common/Common.h"
#include "../Common/Download.h"

int main() {

	std::filesystem::path const current_dir = std::filesystem::current_path();
	std::filesystem::path const configfile = current_dir / "ImageConfig.config";

	Configuration::ReadConfig(configfile);
	Configuration::ViewDebugCurrentConfig();

	bool const use_switch = Configuration::ConfigMap["UseSwitchConfiguration"];
	auto const layout = ImageAssets::SelectLayout(use_switch, Configuration::ConfigMap["UseXboxConfiguration"]);
	if (layout.download_repository.empty()) {
		LOG("ERROR: Configure the private base-file repository in Shared/Cloud.h.", HERE, "Maid");
		return EXIT_FAILURE;
	}
	std::optional<ImageAssets::DownloadSource> source;
	if (Configuration::ConfigMap["FileOnDemand"]) {
		std::string error;
		source = ImageAssets::ResolveDownloadSource(layout.download_repository, error);
		if (!source) {
			LOG("ERROR: " + error, HERE, "Maid");
			return EXIT_FAILURE;
		}
	}

	bool const compiled = use_switch
		? Console::CompileConsole(current_dir, layout, source)
		: PC::CompilePC(current_dir, layout, source);

	if (!compiled) {
		LOG("ERROR: The image compilation pipeline failed.", HERE, "Maid");
		Common::WaitExit();
		return EXIT_FAILURE;
	}
	LOG("All done!", HERE, "Maid");

	Common::WaitExit();
}
