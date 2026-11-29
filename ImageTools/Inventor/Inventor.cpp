// Team DAIX, 2026
// INVENTOR — extracts graphics assets and platform tools.

#include "../Common/Config.h"
#include "../Common/AssetLayout.h"
#include "../../Shared/Archive.h"
#include "../../Shared/Files.h"

namespace fs = std::filesystem;

static bool Extract(fs::path const& archive, fs::path const& destination, fs::path const& tools) {
	if (!fs::is_regular_file(archive)) {
		LOG("ERROR: File not found for extraction: " + archive.string(), HERE, "Inventor");
		return false;
	}
	if (DAIXArchive::Extract(DAIXArchive::SevenZipExecutable(tools), archive, destination) != 0) {
		LOG("ERROR: Extraction failed for file: " + archive.string(), HERE, "Inventor");
		return false;
	}
	return true;
}

static bool InstallBaseArchive(fs::path const& archive, fs::path const& destination) {
	std::error_code error;
	DAIXFiles::TemporaryDirectory staging(destination.parent_path(), error);
	if (error) {
		LOG("ERROR: Could not create a staging directory: " + error.message(), HERE, "Inventor");
		return false;
	}

	auto const extracted = staging.path() / "extracted";
	if (!Extract(archive, extracted, destination.parent_path())) return false;
	auto entry = fs::directory_iterator(extracted, error);
	auto const end = fs::directory_iterator{};
	if (error || entry == end || !fs::is_directory(entry->symlink_status(error)) || error) {
		LOG("ERROR: The base archive must contain one top-level directory.", HERE, "Inventor");
		return false;
	}
	auto const source = entry->path();
	entry.increment(error);
	if (error || entry != end) {
		LOG("ERROR: The base archive must contain one top-level directory.", HERE, "Inventor");
		return false;
	}

	auto const previous = staging.path() / "previous";
	bool const had_previous = fs::exists(destination, error);
	if (!error && had_previous) fs::rename(destination, previous, error);
	if (error) {
		LOG("ERROR: Could not stage the existing base files: " + error.message(), HERE, "Inventor");
		return false;
	}
	fs::rename(source, destination, error);
	if (!error) return true;

	LOG("ERROR: Could not install the extracted base files: " + error.message(), HERE, "Inventor");
	if (had_previous) {
		fs::rename(previous, destination, error);
		if (error) {
			auto const retained = staging.Release() / "previous";
			LOG("ERROR: Could not restore the previous base files. They are in " + retained.string(), HERE, "Inventor");
		}
	}
	return false;
}

int main() {
	auto const current_dir = fs::current_path();
	Configuration::ReadConfig(current_dir / "ImageConfig.config");
	Configuration::ViewDebugCurrentConfig();

	bool const use_switch = Configuration::ConfigMap["UseSwitchConfiguration"];
	bool const use_xbox = Configuration::ConfigMap["UseXboxConfiguration"];
	auto const layout = ImageAssets::SelectLayout(use_switch, use_xbox);
	auto const base = current_dir / layout.graphics_repository / layout.base_folder;
	if (!fs::is_directory(base)) {
		LOG("ERROR: The base folder could not be found: " + base.string(), HERE, "Inventor");
		return EXIT_FAILURE;
	}

	LOG("Extracting archives...", HERE, "Inventor");
	bool const full_download = !Configuration::ConfigMap["FileOnDemand"];
	auto const downloaded = base / layout.download_repository;
	if (full_download) {
		if (layout.download_repository.empty()) {
			LOG("ERROR: Configure the private base-file repository in Shared/Cloud.h.", HERE, "Inventor");
			return EXIT_FAILURE;
		}
		if (!InstallBaseArchive(current_dir / "main.zip", downloaded)) return EXIT_FAILURE;
	}

	std::vector<std::string> const tools = use_switch
		? std::vector<std::string>{"UAFGJ"}
		: std::vector<std::string>{"SPCTool", "SRDTool"};
	for (auto const& tool : tools) {
		if (!Extract(base / DAIXArchive::PlatformArchiveName(tool), current_dir, base)) return EXIT_FAILURE;
	}

#ifndef _WIN32
	Common::executeBatch("chmod -R +x *");
#endif

	if (full_download) {
		LOG("Copying original assets...", HERE, "Inventor");
		std::error_code error;
		if (!DAIXFiles::CopyDirectory(downloaded, base / "danganronpa_files_copy", error)) {
			LOG("ERROR: Could not copy the original assets: " + error.message(), HERE, "Inventor");
			return EXIT_FAILURE;
		}
	}

	auto const xbox_archive = base / "xbox.7z";
	if (use_xbox && fs::exists(xbox_archive) && !Extract(xbox_archive, base.parent_path(), base)) return EXIT_FAILURE;

	Common::WaitExit();
}
