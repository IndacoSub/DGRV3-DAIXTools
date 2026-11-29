// Team DAIX, 2026
// MAID — CONSOLE COMPILATION PIPELINE

// The majority of this code was written between 2020 and 2022

// This tool's purpose is:
// Maid’s console pipeline performs PNG/TGA → AssetBundle/sharedassets injection
// for the Nintendo Switch / Unity-based versions of Danganronpa V3. It handles:
//   • PNG/TGA preprocessing (folder normalization, asset/bundle detection)
//   • FileOnDemand cloud fallback for missing .ab/.assets files
//   • Unity asset injection via UAFGJ
//   • Multithreaded AssetBundle/sharedassets compilation
//   • Automatic grouping of PNGs by their target container
//   • Manual injection of SDF font files into sharedassets0.assets
//
// Unlike the PC pipeline, console builds do not use SRD/SPC archives. Instead,
// all textures are inserted directly into Unity AssetBundles (.ab) or engine
// sharedassets files (.assets). This pipeline mirrors the structure of the PC
// workflow but adapts it to Unity’s asset system.

#include <thread>

#include "compile_console.h"

#include "../Common/Common.h"
#include "../../Shared/Strings.h"

namespace Console {

	// Main entry point for console (Switch/Unity) image compilation.
	// Console builds use Unity AssetBundles (.ab) and sharedassets files instead of SPC/SRD.

	bool CompileConsole(std::filesystem::path const& current_dir, ImageAssets::Layout const& layout,
		std::optional<ImageAssets::DownloadSource> const& source) {

		std::filesystem::path const dgrv3path = current_dir / layout.graphics_repository;
		auto const root = dgrv3path / layout.base_folder / layout.download_repository;

		std::vector<std::string> seen{};

		// List of files to compile
		// Scan the graphics repository for PNG/TGA files and determine which AssetBundle
		// or sharedassets file each one belongs to. Builds the FileStructure list.

		std::vector<Common::FileStructure> const fs_vec = PreprocessPNG(dgrv3path, root, std::ref(seen));

		// Compile all modified PNGs into their corresponding AssetBundles or sharedassets files.
		if (!CompileImages(fs_vec, seen, root, source)) return false;

		auto assets = root / "Data" / "sharedassets0.assets";

		// List of font files to inject
		// Unity fonts must be manually injected into sharedassets0.assets.
		// These text files contain SDF font data used by the engine.

		std::vector<std::filesystem::path> fonts = {
			dgrv3path / "Data" / "sharedassets0" / "FOT-HummingStd-D.txt",
			dgrv3path / "Data" / "sharedassets0" / "FOT-NewRodinPro-DB SDF.txt"
		};

		// Inject each font into sharedassets0.assets using UAFGJ.
		// UAFGJ is Team DAIX’s Unity asset injector, built on top of UABEA’s
		// asset/bundle manipulation APIs. It can replace textures and text
		// inside .assets and .ab files by rewriting Unity’s serialized data.
		// Skip if either the font file or the target asset is missing.
		// UAFGJ is the Unity asset injector used by the console pipeline.

		for (const auto& font : fonts) {
			if (std::filesystem::exists(font) && std::filesystem::exists(assets)) {
				if (!CalculateABOrAsset(current_dir, font.string(), assets.string())) return false;
			}
			else {
				LOG("Skipping font injection: missing " + font.string() + " or " + assets.string(), HERE, "Maid");
			}
		}

		return true;
	}

	// Compile all AssetBundles / sharedassets files referenced by PNGs.
	// Handles downloading missing files (FileOnDemand), sorting, and multithreaded processing.

	bool CompileImages(std::vector<Common::FileStructure> const& fs_vec, std::vector<std::string> const& seen,
		std::filesystem::path const& root, std::optional<ImageAssets::DownloadSource> const& source) {

		// FileOnDemand: download only the specific AssetBundles needed for compilation
		// instead of cloning the entire graphics repository.

		if (source) {
			LOG("Downloading ABs / Assets...", HERE, "Maid");

			// Iterate through files that have been "seen"
			// For each required AssetBundle, download it if missing.
			// DownloadABOrAsset() handles path normalization and retry logic.

			for (auto const& file : seen) {
				if (!std::filesystem::exists(file)) {
					if (!DownloadABOrAsset(*source, root, file)) return false;
				}
			}
		}

		LOG("Sorting AB / Assets...", HERE, "Maid");

		// Group PNG entries by their target AssetBundle/sharedassets file.
		// This allows parallel compilation per container.

		Common::SplitType const split_ab = SortEntriesByABOrAsset(fs_vec, seen);

		LOG("Calculating " + std::to_string(split_ab.size()) + " ABs / Assets...", HERE, "Maid");

		if (!Maid::CompileContainers(split_ab, std::chrono::seconds(300), CalculateAllEntriesABOrAsset)) return false;

		LOG("Done!", HERE, "Maid");
		return true;
	}

	// Scan the repo for PNG/TGA files and determine their target AssetBundle or sharedassets file.
	// Builds FileStructure entries and tracks which containers are needed.

	std::vector<Common::FileStructure> PreprocessPNG(std::filesystem::path const& dgrv3path, std::filesystem::path const& where, std::vector<std::string>& seen) {

		std::vector<Common::FileStructure> fs_vec{};

		// Iterate through the configured console graphics repository.
		// And look for .png files inside any subdirectory
		for (auto const& file : std::filesystem::recursive_directory_iterator(dgrv3path)) {

			if (file.is_directory()) {
				// We don't care about folders, we only need to find .png
				continue;
			}

			std::string const file_str = file.path().string();

			// Accept .png, .PNG, .tga, .TGA — console assets may use either format.

			std::size_t find_png = file_str.find(".png");
			if (find_png == std::string::npos || find_png == 0) {
				// Invalid file or name
				find_png = file_str.find(".PNG");
				if (find_png == std::string::npos || find_png == 0) {
					// Try .tga
					find_png = file_str.find(".tga");
					if (find_png == std::string::npos || find_png == 0) {
						find_png = file_str.find(".TGA");
						if (find_png == std::string::npos || find_png == 0) {
							continue;
						}
					}
				}
			}

			// We don't want ALTs (even if the option is enabled)

			if (Common::StringContains(file_str, "ALT_")) {
				continue;
			}

			auto relative = DAIXFiles::RelativePath(dgrv3path, file.path().parent_path());
			if (relative.empty() || relative == ".") continue;

			Common::FileStructure fs{};
			fs.PNG_RepoName = file_str;
			fs.PNG_ActualName = file_str;

			// Unity uses "sharedassetsX.assets" for engine assets and ".ab" for bundles.
			bool const is_asset = relative.string().find("sharedassets") != std::string::npos;
			relative += is_asset ? ".assets" : ".ab";
			fs.AssetOrBundle_Filename = (where / relative).string();

			std::string const a_or_b = fs.AssetOrBundle_Filename;
			//std::transform(a_or_b.begin(), a_or_b.end(), a_or_b.begin(),
				//[](unsigned char c) { return std::tolower(c); });
			auto const find_in_seen = std::find(seen.begin(), seen.end(), a_or_b);
			if (find_in_seen == seen.end()) {
				seen.push_back(a_or_b);
			}

			fs_vec.push_back(fs);
		}

		return fs_vec;
	}

	// Called in CompileImages() above
	// Download a single AssetBundle or sharedassets file from the cloud repo.
	// Handles path normalization, case-insensitive retries, and copying into the working folder.

	bool DownloadABOrAsset(ImageAssets::DownloadSource const& source, std::filesystem::path const& root,
		std::filesystem::path const& destination) {
		auto const relative = DAIXFiles::RelativePath(root, destination);
		if (relative.empty() || relative == ".") return false;

		auto const name = relative.filename().string();
		auto const lowercase = relative.parent_path() / DAIXStrings::LowerAscii(name);
		auto uppercase_name = name;
		for (char& character : uppercase_name) {
			if (character >= 'a' && character <= 'z') character = static_cast<char>(character - 'a' + 'A');
		}
		auto const uppercase = relative.parent_path() / uppercase_name;
		std::vector<std::filesystem::path> candidates{relative};
		if (lowercase != relative) candidates.push_back(lowercase);
		if (uppercase != relative && uppercase != lowercase) candidates.push_back(uppercase);
		if (ImageAssets::DownloadAsset(source, root, destination, candidates)) return true;

		LOG("ERROR: Could not download " + relative.string(), HERE, "Maid");
		return false;
	}

	// Group FileStructure entries by their target AssetBundle/sharedassets file.
	// Each group corresponds to one compilation thread.

	Common::SplitType SortEntriesByABOrAsset(std::vector<Common::FileStructure> const& entries, std::vector<std::string> const& container_list) {

		Common::SplitType split{ {{}} };
		split.resize(entries.size());

		for (auto const& en : entries) {
			// Multithread by AB_Filename
			// Finds .ab / .assets using std::find and parallelizes work
			// Result in a 30-35% increase in performance

			std::string const name = en.AssetOrBundle_Filename;
			//std::transform(name.begin(), name.end(), name.begin(),
				//[](unsigned char c) { return std::tolower(c); });

			auto const it = std::find(container_list.begin(), container_list.end(), name);
			if (it == container_list.end() || name.empty()) {
				// Couldn't be found...?
				LOG("ERROR: Invalid .ab or .assets file: " + std::to_string(std::distance(container_list.begin(), it)), HERE, "Maid");
				continue;
			}

			std::uint64_t const distance = std::distance(container_list.begin(), it);
			if (distance >= container_list.size()) {
				// Invalid index...?
				LOG("ERROR: Invalid index", HERE, "Maid");
				return {};
			}

			if (distance >= split.size()) {
				// Invalid array...?
				LOG("ERROR: Invalid array (distance: " + std::to_string(distance) + ", array size: " + std::to_string(split.size()) + ")", HERE, "Maid");
				return {};
			}

			// Add to an array sorted by .ab or .assets
			split[distance].push_back(en);
		}

		return split;
	}

	// Each worker processes the assets of one container in order.
	bool CalculateAllEntriesABOrAsset(std::vector<Common::FileStructure> const& entries, DAIXProcess::Deadline deadline) {
		auto const current_dir = std::filesystem::current_path();
		for (auto const& entry : entries) {
			if (!CalculateABOrAsset(current_dir, entry.PNG_ActualName, entry.AssetOrBundle_Filename, deadline)) return false;
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
		}
		return true;
	}

	bool CalculateABOrAsset(std::filesystem::path const& location, std::string const& input_file, std::string const& container,
		DAIXProcess::Deadline deadline) {
		if (container.empty()) return true;
		auto const tool = location / DAIXProcess::ExecutableName("UAFGJ");
		return Maid::RunCompiler(tool, {DAIXProcess::PathArgument(container), DAIXProcess::PathArgument(input_file)}, container, deadline);
	}
}
