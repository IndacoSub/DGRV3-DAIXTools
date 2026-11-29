// Team DAIX, 2026
// MAID — CONSOLE COMPILATION DEFINITIONS

// The majority of this code was written between 2020 and 2022

// This file's purpose is:
// compile_console.h declares the function prototypes and shared state used by
// Maid’s Nintendo Switch / Unity image compilation pipeline. It defines:
//
//   • PreprocessPNG() for scanning PNG/TGA files and resolving their target
//     Unity AssetBundle/sharedassets containers
//   • CompileImages() for batching and compiling Unity assets
//   • DownloadABOrAsset() for FileOnDemand cloud retrieval of .ab/.assets files
//   • SortEntriesByABOrAsset() for grouping PNGs by their target container
//   • CalculateAllEntriesABOrAsset() and CalculateABOrAsset() for invoking
//     UAFGJ and performing actual Unity asset injection
//
// This header provides the structural interface for compile_console.cpp,
// enabling Maid to perform Unity‑based texture injection for console builds.

#pragma once

#include "Maid.h"
#include "../Common/Download.h"

namespace Console {

	bool CompileConsole(std::filesystem::path const& current_dir, ImageAssets::Layout const& layout,
		std::optional<ImageAssets::DownloadSource> const& source);
	std::vector<Common::FileStructure> PreprocessPNG(std::filesystem::path const& dgrv3path, std::filesystem::path const& where, std::vector<std::string>& seen);
	bool CompileImages(std::vector<Common::FileStructure> const& fs_vec, std::vector<std::string> const& seen,
		std::filesystem::path const& root, std::optional<ImageAssets::DownloadSource> const& source);
	bool DownloadABOrAsset(ImageAssets::DownloadSource const& source, std::filesystem::path const& root,
		std::filesystem::path const& destination);
	Common::SplitType SortEntriesByABOrAsset(std::vector<Common::FileStructure> const& entries, std::vector<std::string> const& container_list);
	bool CalculateAllEntriesABOrAsset(std::vector<Common::FileStructure> const& entries, DAIXProcess::Deadline deadline);
	bool CalculateABOrAsset(std::filesystem::path const& location, std::string const& input_file, std::string const& container,
		DAIXProcess::Deadline deadline = {});
}
