// Team DAIX, 2026
// V3DAILYMANAGER — FILE OPERATIONS
//
// The majority of this code was written between 2020 and 2022
//
// This file contains all filesystem‑related utilities used by the DAILY
// automation pipeline. DAILY is completely separate from DAIXTOOLS and acts
// as a CI/CD system for Danganronpa V3 modding.
//
// These functions handle:
//   • Reading translation progress percentages
//   • Comparing files (.ups) between Daily and local builds
//   • Copying files with filters and preserving relative paths
//   • Cleaning directories before a new DAILY run
//   • Deleting specific Daily artifacts (UPS normals, Raw folders, etc.)
//   • Counting files for safe‑mode checks
//
// *** DELETION WARNING ***
//
// DeleteEverything() and DeleteEverything2() validate DAILY's staging marker;
// DeleteFolder(), DeleteDaily(), and DeleteUPSNormals() operate on paths passed
// by their callers. V3DailyManager.cpp separately rejects normal startup in a
// non-empty launch folder. Keep both safeguards in mind.


#include "files.h"
#include "../../Shared/Files.h"
#include "../../Shared/Strings.h"

#include <array>
#include <fstream>
#include <iostream>
#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <functional>

#ifdef _WIN32
#include <Windows.h>
#endif
#include <unordered_set>

namespace Files {
	// GetPercentages()
	// Reads percentage_res.txt and maps each line to a predefined category
	// (Chapter 1, Chapter 2, Prologue, etc.).
	//
	// DAILY uses this to update README.md and README_EN.md with translation
	// progress percentages.
	//
	// Steps:
	//   1. Check if percentage_res.txt exists
	//   2. Read each line and pair it with a category name
	//   3. Swap Prologue with "Extra Mode(s)" (historical quirk)
	//   4. Return formatted strings

	std::vector<std::string> GetPercentages(fsys::path const& current_dir) {

		std::cout << "Checking percentages..." << std::endl;

		std::array<std::string, 15> static const possible_folders{
		"Extra Mode(s)",
		"Chapter 1",
		"Chapter 2",
		"Chapter 3",
		"Chapter 4",
		"Chapter 5",
		"Chapter 6",
		"Epilogue",
		"Gallery",
		"Generic Text",
		"Map Object Names",
		"Prologue",
		"Subroutine",
		"Test",
		"Total"
		};

		std::string const percentage_file = (current_dir / "percentage_res.txt").string();
		if (!fsys::exists(percentage_file)) {
			std::cout << "Couldn't find percentage file!" << std::endl;
			return {};
		}

		std::array<std::string, 15> rows{};
		std::string temp{};
		std::ifstream percentage_in(percentage_file, std::ios::in);
		if (!percentage_in) {
			std::cout << "Couldn't open percentage file!" << std::endl;
			return {};
		}
		std::size_t cont = 0;
		while (std::getline(percentage_in, temp)) {
			if (cont >= rows.size()) return {};
			if (!temp.empty() && temp.back() == '\r') temp.pop_back();
			auto const first = temp.find_first_not_of(" \t\r\n");
			temp = first == std::string::npos ? std::string{} : temp.substr(first, temp.find_last_not_of(" \t\r\n") - first + 1);
			rows[cont++] = temp;
		}
		percentage_in.close();
		if (percentage_in.bad() || cont != rows.size()) {
			std::cout << "Percentage file has " << cont << " rows; expected " << rows.size() << "." << std::endl;
			return {};
		}

		std::cout << "Loaded percentage file" << std::endl;

		// Preserve the historical Prologue/Extra Mode swap without shifting labels
		// when one of the report rows is blank.
		std::swap(rows[0], rows[11]);
		std::vector<std::string> ret;
		ret.reserve(rows.size());
		for (std::size_t index = 0; index < rows.size(); ++index) {
			if (rows[index].empty()) {
				ret.push_back(possible_folders[index] + ": N/A");
			}
			else {
				ret.push_back(possible_folders[index] + ": " + rows[index] + "%");
			}
		}

		return ret;
	}

	// IsSTDEqualSame()
	// Compares two files using std::equal.
	//
	// Returns:
	//   -1  → file open error
	//   -2  → size mismatch
	//    0  → equal
	//    1  → different
	//
	// Used by DAILY to detect whether .ups files have changed.

	int IsSTDEqualSame(fsys::path const& p1, fsys::path const& p2) {
		std::ifstream first(p1, std::ios::binary | std::ios::ate);
		std::ifstream second(p2, std::ios::binary | std::ios::ate);
		auto remaining = static_cast<std::streamoff>(first.tellg());
		auto const second_size = static_cast<std::streamoff>(second.tellg());
		if (remaining < 0 || second_size < 0) return -1;
		if (remaining != second_size) return -2;
		if (!first.seekg(0) || !second.seekg(0)) return -1;

		std::array<char, 32 * 1024> left;
		std::array<char, 32 * 1024> right;
		while (remaining > 0) {
			auto const count = (std::min)(remaining, static_cast<std::streamoff>(left.size()));
			if (!first.read(left.data(), count) || !second.read(right.data(), count)) return -1;
			if (!std::equal(left.begin(), left.begin() + count, right.begin())) return 1;
			remaining -= count;
		}
		return 0;
	}

	void CopyRecursive(fsys::path const& src, fsys::path const& target) {
		std::cout << "Copying Baked..." << std::endl;
		std::error_code error;
		if (!DAIXFiles::CopyDirectory(src, target, error)) {
			throw fsys::filesystem_error("Could not copy directory", src, target, error);
		}
		std::cout << "Done copying." << std::endl;
	}

	std::size_t CopyFilesWithFilter(fsys::path const& src, fsys::path const& target,
		std::string const& filetype, bool recursive) {
		if (!fsys::is_directory(src)) {
			throw fsys::filesystem_error("Copy source is not a directory", src, std::make_error_code(std::errc::not_a_directory));
		}
		if (fsys::exists(target) && !fsys::is_directory(target)) {
			throw fsys::filesystem_error("Copy destination is not a directory", target, std::make_error_code(std::errc::not_a_directory));
		}
		fsys::create_directories(target);

		auto const wanted_extension = DAIXStrings::LowerAscii(filetype);
		std::size_t copied = 0;
		auto const copy_one = [&](fsys::directory_entry const& entry) {
			if (!entry.is_regular_file() || DAIXStrings::LowerAscii(entry.path().extension().string()) != wanted_extension) return;
			auto const destination = target / entry.path().lexically_relative(src);
			fsys::create_directories(destination.parent_path());
			fsys::copy_file(entry.path(), destination, fsys::copy_options::overwrite_existing);
			if (!fsys::is_regular_file(destination)) {
				throw fsys::filesystem_error("Copy did not produce a file", entry.path(), destination, std::make_error_code(std::errc::io_error));
			}
			++copied;
		};

		if (recursive) {
			for (auto const& entry : fsys::recursive_directory_iterator(src)) copy_one(entry);
		}
		else {
			for (auto const& entry : fsys::directory_iterator(src)) copy_one(entry);
		}
		std::cout << "Copied " << copied << " " << filetype << " file(s) to " << target << std::endl;
		return copied;
	}

	// AppendFolder()
	// Ensures that all parent folders exist before creating a new folder.
	//
	// DAILY uses this when preparing the "Raw" folder inside LatestAutomaticBuild.

	fsys::path AppendFolder(fsys::path const& mypath, std::string const& str) {
		fsys::path const ret = mypath / str;
		if (fsys::exists(ret) && !fsys::is_directory(ret)) {
			throw fsys::filesystem_error("Path component is not a directory", ret, std::make_error_code(std::errc::not_a_directory));
		}
		fsys::create_directories(ret);
		return ret;
	}

	// DeleteFolder()
	// Simple wrapper around remove_all() with exception handling.

	void DeleteFolder(std::string const& folder) {

		try {
			fsys::remove_all(folder);
		}
		catch (std::exception& ex) {
			std::cout << ex.what() << std::endl;
		}
	}

	// CheckDifferent()
	// Compares local .ups files against the Daily repository's Raw folder.
	//
	// Logic:
	//   • Raw folder = build_fd / "Raw"
	//   • For each .ups file:
	//       - Check if Raw version exists
	//       - Compare the file sizes and contents
	//       - If ANY file differs → DAILY must rebuild
	//   • Compare without modifying Raw
	//
	// Returns:
	//   true  → at least one file is different (build required)
	//   false → all files identical (no build needed)

	bool CheckDifferent(fsys::path const& build_fd, std::vector<std::string> const& files_vec) {
		bool has_changes = false;
		fsys::path const raw_dir = build_fd / "Raw";
		for (auto const& file : files_vec) {
			fsys::path const source(file);
			fsys::path relative;
			bool after_distribute = false;
			for (auto const& component : source) {
				if (!after_distribute) {
					after_distribute = component == "Distribute";
					continue;
				}
				relative /= component;
			}
			if (relative.empty()) relative = source.filename();
			fsys::path const previous = raw_dir / relative;
			if (!fsys::is_regular_file(previous)) {
				has_changes = true;
				continue;
			}
			int const comparison = IsSTDEqualSame(source, previous);
			if (comparison == -1) {
				throw fsys::filesystem_error("Could not read files during incremental comparison", source, previous,
					std::make_error_code(std::errc::io_error));
			}
			has_changes |= comparison != 0;
		}
		// This comparison is intentionally read-only. Raw snapshots are only written
		// after a successful build if incremental mode is enabled in a future change.
		return has_changes;
	}

	// DeleteDaily()
	// Deletes an entire Daily repository folder using rmdir /s /q.
	//
	// Used when DAILY needs to reset a repository before cloning.

	void DeleteDaily(std::string const repo_name) {
		std::error_code ec;
		fsys::remove_all(fsys::path(repo_name), ec);
		if (ec) throw fsys::filesystem_error("Could not remove DAILY repository", repo_name, ec);
	}

	// CountFilesInPath()
	// Counts all non‑directory entries.
	//
	// DAILY uses this for safe‑mode checks to prevent running in a dirty folder.

	std::uint64_t CountFilesInPath(fsys::path const& where) {

		std::uint64_t count = 0;
		for (auto const& file : fsys::recursive_directory_iterator(where)) {
			if (file.is_directory()) {
				continue;
			}

			count++;
		}

		return count;
	}

	// Removes only the toolchain checkout directly under DAILY's owned staging dir.
	void DeleteEverything(fsys::path const& where, fsys::path const& current_dir) {
		if (!fsys::is_regular_file(current_dir / ".v3daily-staging-owner") ||
			where.lexically_normal().parent_path() != current_dir.lexically_normal() || where.filename() != Cloud::daily_tools_repo_name) {
			throw std::invalid_argument("Refusing to remove a path outside DAILY staging: " + where.string());
		}
		std::error_code status_error;
		if (fsys::is_symlink(fsys::symlink_status(where, status_error))) {
			throw std::invalid_argument("Refusing to remove a symlink as the DAILY toolchain checkout: " + where.string());
		}
		if (status_error && status_error != std::errc::no_such_file_or_directory) {
			throw fsys::filesystem_error("Could not inspect DAILY toolchain checkout", where, status_error);
		}
		std::error_code ec;
		fsys::remove_all(where, ec);
		if (ec) throw fsys::filesystem_error("Could not remove DAILY toolchain checkout", where, ec);
		std::cout << "Removed previous DAILY toolchain checkout." << std::endl;
	}

	// Removes previously generated DAILY outputs from the owned staging directory.
	void DeleteEverything2(const fsys::path& current_dir) {
		if (!fsys::is_regular_file(current_dir / ".v3daily-staging-owner")) {
			throw std::invalid_argument("Refusing to clean a directory not owned by DAILY staging: " + current_dir.string());
		}
		std::vector<std::string> managedTargets = {
			"Baked", Cloud::text_repo_name, Cloud::text_repo_en_name, "EXTRACTED_FILES", "REPACKED_FILES", "stx_folder", "wrd_folder",
			"arrow_report.txt", "charcount_res.txt", "conflicts.txt", "detailed_charcount_rex.txt",
			"different_hashes.txt", "different_lines.txt", "different_part2.txt", "dolog.txt", "eh_report.txt",
			"file_copied.txt", "fonttools_log.txt", "imagetools_log.txt", "list_changed.txt", "percentage_res.txt",
			"randomizer_report.txt", "sha_diff.txt", "texttols_log.txt", "var_replace_map.txt", "variablechecker.txt",
			"variablechecker_short.txt", "words_counted.txt", "classdatabase_license.txt", "vgit_failed.txt", "ropeway_failed.txt",
			"branches.txt", "Distribute", "Distribute-GFX",
			"Distribute-Font", "Distribute-PC", "Distribute-Switch", "Distribute-Xbox", "ModifiedFiles", "ModifiedFiles-GFX",
			"ModifiedFiles-Font", "ModifiedFiles-PC", "ModifiedFiles-Switch", "ModifiedFiles-Xbox",
			Cloud::gfx_repo_name_pc, Cloud::gfx_repo_name_switch, Cloud::font_repo_name
		};
		if (std::find(managedTargets.begin(), managedTargets.end(), base_repo_name) == managedTargets.end()) {
			managedTargets.push_back(base_repo_name);
		}
		static std::unordered_set<std::string> const protected_exts{ ".cpp", ".h", ".hpp", ".vcxproj", ".sln", ".user", ".filters" };
		std::function<void(fsys::path const&)> remove_managed = [&](fsys::path const& path) {
			std::error_code ec;
			fsys::file_status const status = fsys::symlink_status(path, ec);
			if (ec == std::errc::no_such_file_or_directory) return;
			if (ec) throw fsys::filesystem_error("Could not inspect managed DAILY path", path, ec);
			if (fsys::is_symlink(status) || fsys::is_regular_file(status)) {
				std::string extension = path.extension().string();
				std::transform(extension.begin(), extension.end(), extension.begin(),
					[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
				if (!protected_exts.contains(extension)) fsys::remove(path);
				return;
			}
			if (!fsys::is_directory(status)) return;
			std::vector<fsys::path> children;
			for (auto const& child : fsys::directory_iterator(path)) children.push_back(child.path());
			for (auto const& child : children) remove_managed(child);
			if (fsys::is_empty(path)) fsys::remove(path);
		};
		for (auto const& target : managedTargets) remove_managed(current_dir / target);
	}

	// DeleteUPSNormals()
	// Removes *_patch_normal.ups files.
	//
	// These are temporary artifacts created during UPS generation and should not
	// be uploaded to Daily repositories.

	void DeleteUPSNormals(fsys::path const& where) {
		std::vector<std::string> delete_vec{};

		for (auto const& file : fsys::recursive_directory_iterator(where)) {
			if (file.is_directory()) {
				continue;
			}
			std::string extension = file.path().extension().string();
			std::transform(extension.begin(), extension.end(), extension.begin(),
				[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			std::string filename = file.path().stem().string();
			std::transform(filename.begin(), filename.end(), filename.begin(),
				[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			if (extension == ".ups" && filename.ends_with("_patch_normal")) {
				delete_vec.push_back(file.path().string());
			}
		}

		for (auto const& del : delete_vec) {
			std::cout << "Deleting UPS normal: " << del << std::endl;
			fsys::remove_all(del);
		}
	}
}
