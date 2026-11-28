// Team DAIX, 2026
// V3DAILYMANAGER — DISTRIBUTION PIPELINE
//
// The majority of this code was written between 2020 and 2022
//
// This file contains the final stage of the DAILY automation pipeline:
// distributing compiled text, graphics, and font patches into the correct
// Daily repositories for each platform.
//
// DAILY is completely separate from DAIXTOOLS. It does not compile anything;
// instead, it *runs* external toolchains (TextTools, ImageTools, FontTools)
// and then organizes their output into platform‑specific folder structures.
//
// This file handles:
//   • Running TextTools / ImageTools / FontTools per platform
//   • Preparing platform‑specific directory layouts (PC, Switch, Xbox)
//   • Copying .ups patches into the correct game folders
//   • Copying baked text, logs, and SPC files into Daily repos
//   • Cleaning unneeded platform folders (Unity builds)
//   • Renaming Distribute/ModifiedFiles folders per platform
//
// This is the most complex part of DAILY — it transforms raw tool output
// into the final Daily build structure ready for upload.


#include "distribution.h"

#include <iostream>
#include <algorithm>
#include <array>
#include <cctype>
#include <stdexcept>

#include "files.h"

#include "process.h"

namespace Distribution {
	std::string Lowercase(std::string value) {
		std::transform(value.begin(), value.end(), value.begin(),
			[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return value;
	}

	bool HasPathComponent(fsys::path const& path, std::string const& expected) {
		for (auto const& component : path) {
			if (Lowercase(component.string()) == expected) return true;
		}
		return false;
	}

	void CopyOptionalSpcFiles(fsys::path const& current_dir, fsys::path const& source,
		fsys::path const& destination) {
		if (!fsys::exists(source)) {
			std::cout << "No modified SPC output in " << source << std::endl;
			return;
		}
		if (!fsys::is_directory(source)) {
			throw fsys::filesystem_error("Modified SPC source is not a directory", source,
				std::make_error_code(std::errc::not_a_directory));
		}
		Files::CopyFilesWithFilter(current_dir, source, destination, ".spc", true);
	}

	// DeleteUnneededPlatforms()
	// Removes platform folders that are not relevant to the current build.
	//
	// Used only for Unity platforms (Switch / Android).
	//
	// Logic:
	//   • Keep only "master" and the folder matching platform_internal
	//   • Delete everything else
	//
	// This prevents Unity builds from containing leftover folders from other
	// platforms (e.g., Switch build containing Android folders).

	void DeleteUnneededPlatforms(fsys::path from_where, std::string const& platform_internal) {

		std::vector<std::string> static const whitelisted = {
			"master",
		};

		std::vector<std::string> to_delete{};

		for (auto const& file : fsys::directory_iterator(from_where)) {
			if (!file.is_directory()) {
				continue;
			}

			std::string const filename = file.path().filename().string();

			auto const whitelist_it = std::find(whitelisted.begin(), whitelisted.end(), filename);
			bool const is_whitelisted = whitelist_it != whitelisted.end();
			if (is_whitelisted) {
				continue;
			}

			if (filename == platform_internal) {
				continue;
			}

			to_delete.push_back(file.path().string());
		}

		for (auto const& fold : to_delete) {
			std::cout << "DeleteUnneededPlatforms - Deleting directory: " << fold << std::endl;
			fsys::remove_all(fold);
		}
	}

	std::size_t CopyUpsTree(fsys::path const& source, fsys::path const& destination) {
		std::size_t copied = 0;
		for (auto const& entry : fsys::recursive_directory_iterator(source)) {
			if (!entry.is_regular_file()) continue;
			std::string const extension = Lowercase(entry.path().extension().string());
			if (extension != ".ups") continue;
			fsys::path const target = destination / fsys::relative(entry.path(), source);
			fsys::create_directories(target.parent_path());
			fsys::copy_file(entry.path(), target, fsys::copy_options::overwrite_existing);
			if (!fsys::is_regular_file(target)) {
				throw fsys::filesystem_error("UPS distribution copy did not produce a file", entry.path(), target,
					std::make_error_code(std::errc::io_error));
			}
			++copied;
		}
		return copied;
	}

	// DistributeFiles()
	// This is the core of DAILY’s distribution logic.
	//
	// DAILY calls this once per platform. It performs:
	//
	//   1. Cleanup of working directory (DeleteEverything2)
	//   2. Run TextTools / ImageTools / FontTools depending on flags
	//   3. Prepare platform‑specific folder structure
	//   4. Copy .ups patches into correct game folders
	//   5. Copy baked text into Daily‑Text repo
	//   6. Copy logs into Daily‑Log repo
	//   7. Copy SPC files into Daily‑SPC repo
	//   8. Rename Distribute/ModifiedFiles folders to include platform name
	//
	// This function is the heart of DAILY — it transforms raw tool output into
	// the final Daily build layout.

	bool DistributeFiles(Platform const& p, fsys::path const& build_fd, fsys::path const& cur,
		fsys::path const& img_dir, fsys::path const& font_dir, fsys::path const& tools_loc,
		std::string const& repo_owner, std::string const& base_repo_name,
		fsys::path const& distfolder, fsys::path const& bakedfold, fsys::path const& baked_destination,
		fsys::path const& copy_log_to, fsys::path const& find_spc, fsys::path const& copy_spc_to,
		fsys::path const& find_spc_gfx, fsys::path const& find_spc_font)
	{
		if (p == Platform::Switch && no_text && no_gfx && !no_font) {
			std::cerr << "FontTools is unsupported on Switch, and no other build phase was requested." << std::endl;
			return false;
		}

		fsys::path build_platform = build_fd;
		fsys::path distribution = distfolder;
		fsys::path dist_base = distribution; // keep original for Switch source paths

		std::string const platform_name = Process::GetPlatformName(p);

		std::cout << "Compiling for platform: " << platform_name << std::endl;

		// Clean the working directory before starting a new platform build.
		// This removes leftover files from previous builds.
		Files::DeleteEverything2(cur);

		// Run TextTools (StackedBooks) unless disabled by --no-text
		std::cout << "Text: " << (no_text ? "false" : "true") << std::endl;
		if (!no_text) {
			if (!Process::RunTextTools(tools_loc, cur, p)) {
				std::cerr << "TextTools failed for " << platform_name << std::endl;
				return false;
			}
		}

		// Run ImageTools (Pianist) unless disabled by --no-gfx
		std::cout << "GFX: " << (no_gfx ? "false" : "true") << std::endl;
		if (!no_gfx) {
			if (!Process::RunImageTools(tools_loc, cur, p)) {
				std::cerr << "ImageTools failed for " << platform_name << std::endl;
				return false;
			}
		}

		// Run FontTools (Monokuma) unless disabled by --no-font
		std::cout << "Font: " << (no_font ? "false" : "true") << std::endl;
		if (!no_font) {
			if (p == Platform::Switch) {
				std::cout << "FontTools skipped: unsupported on Switch." << std::endl;
			}
			else if (!Process::RunFontTools(tools_loc, cur, p, repo_owner, base_repo_name)) {
				std::cerr << "FontTools failed for " << platform_name << std::endl;
				return false;
			}
		}
		if (!no_text && !fsys::is_directory(dist_base)) {
			std::cerr << "TextTools did not produce the required distribution directory: " << dist_base << std::endl;
			return false;
		}
		if (!no_gfx && (!fsys::exists(img_dir) || !fsys::is_directory(img_dir))) {
			std::cerr << "ImageTools did not produce its distribution directory: " << img_dir << std::endl;
			return false;
		}
		if (!no_font && p != Platform::Switch && (!fsys::exists(font_dir) || !fsys::is_directory(font_dir))) {
			std::cerr << "FontTools did not produce its distribution directory: " << font_dir << std::endl;
			return false;
		}

		// Ensure the platform build folder exists (LatestAutomaticBuild/<platform>)
		std::cout << "BuildFD: " << build_fd << std::endl;
		if (!fsys::exists(build_fd)) {
			std::cout << "BuildFD does not exist, creating it..." << std::endl;
			try {
				fsys::create_directories(build_fd);
			}
			catch (std::exception& e) {
				std::cout << e.what() << std::endl;
				return false;
			}
		}

		std::cout << "Distribution folder: " << distribution << std::endl;
		if (!no_text && !fsys::is_directory(distribution)) {
			std::cout << "Distribution folder not found!" << std::endl;
			return false;
		}

		std::cout << "Now distributing..." << std::endl;

		// Text UPS patches are routed into the game's text/patch hierarchy below.
		// ImageTools and FontTools have their own UPS output trees and are copied
		// separately, preserving their paths under Distribute-GFX/ and Distribute-Font/.
		// An empty, valid output directory means that phase produced zero patches.

		std::vector<std::filesystem::path> files_vec{};
		std::vector<std::string> const static files_blacklist{
			"Basic_Character",
			"Basic_Character_patch",
			"Basic_Character_patch.ups",
			"DebugMenuInfo_DebugMenuInfo",
			"DebugMenuInfo_DebugMenuInfo_patch",
			"DebugMenuInfo_DebugMenuInfo_patch.ups",
			"Gallery_CharacterGallery",
			"Gallery_CharacterGallery_patch",
			"Gallery_CharacterGallery_patch.ups",
			"Gallery_CharacterGalleryMessage",
			"Gallery_CharacterGalleryMessage_patch",
			"Gallery_CharacterGalleryMessage_patch.ups",
		};

		if (!no_text) {
			for (auto const& file : fsys::recursive_directory_iterator(distribution)) {
				std::string const extension = Lowercase(file.path().extension().string());
				if (file.is_regular_file() && extension == ".ups") {
					std::string const filename = Lowercase(file.path().filename().string());
					bool const blacklisted = std::any_of(files_blacklist.begin(), files_blacklist.end(), [&](std::string const& entry) {
						return Lowercase(entry) == filename;
					});
					if (!blacklisted) files_vec.push_back(file.path());
					else std::cout << "Ignoring file found in blacklist: " << file.path() << std::endl;
				}
			}
		}

		std::cout << "Found files from files_vec: " << std::endl;
		for (auto const& ff : files_vec) {
			std::cout << "\t" << ff << std::endl;
		}
		std::cout << std::endl;

		distribution = distribution / platform_name;

		std::cout << "Distributing for platform: " << platform_name << std::endl;

		// DAILY must mimic the real game folder structure for each platform.
		//
		// PC:
		//   <build>/PC/data/win/...
		//
		// Switch (Unity):
		//   <build>/Switch/Data/StreamingAssets/Switch/...
		//
		// Xbox:
		//   <build>/Xbox/Data/WIN/...


		build_platform = Files::AppendFolder(build_platform, platform_name);
		fsys::path before_specific = {};
		bool uses_unity = false;

		switch (p) {
		case Platform::PC:
			build_platform = Files::AppendFolder(build_platform, "data");
			before_specific = build_platform;
			build_platform = Files::AppendFolder(build_platform, "win");
			break;

		case Platform::Switch:
			build_platform = Files::AppendFolder(build_platform, "Data");
			build_platform = Files::AppendFolder(build_platform, "StreamingAssets");
			before_specific = build_platform;
			build_platform = Files::AppendFolder(build_platform, "Switch");
			uses_unity = true;
			break;

		case Platform::Xbox:
			build_platform = Files::AppendFolder(build_platform, "Data");
			before_specific = build_platform;
			build_platform = Files::AppendFolder(build_platform, "WIN");
			break;

		default:
			std::cout << "Unknown platform: " << static_cast<int>(p) << "!" << std::endl;
					return false;
		}

		// Unity-only
		// Unity builds require a "master" folder inside StreamingAssets.
		// DAILY creates it automatically for Switch builds.

		fsys::path master = build_fd / platform_name;
		if (uses_unity) {
			master = Files::AppendFolder(master, "Data");
			master = Files::AppendFolder(master, "StreamingAssets");
			master = Files::AppendFolder(master, "master");
		}

		std::cout << "Preparations: done!" << std::endl;

		// For each .ups file:
		//   • Determine its category:
		//       - game_resident
		//       - wrd_data
		//       - wrd_script
		//       - I18n (Unity only)
		//   • Copy it into the correct folder inside the platform build
		//
		// DAILY reconstructs the game’s internal folder structure so patches can be
		// applied correctly by mod loaders or repackers.

		for (auto const& file : files_vec) {

				std::string file_str = file.string();
				bool is_game_resident = false;
				bool is_wrd_data = false;
				bool is_pb = false;
				std::string dest{};

				std::string const fn = fsys::path(file).filename().string();
				std::string const ups_fn = fn.substr(0, fn.length() - fsys::path(file).extension().string().length()) + ".ups";
				std::string src{};

				std::string const normalized_name = Lowercase(fn);
				std::string const normalized_extension = Lowercase(fsys::path(file).extension().string());
				bool const is_trial_file = normalized_extension == ".ups" &&
					(normalized_name.find("hanron_") != std::string::npos ||
					 normalized_name.find("kokoronpa_08_") != std::string::npos ||
					 normalized_name.find("nico_06_") != std::string::npos ||
					 normalized_name.find("nonstop_") != std::string::npos ||
					 normalized_name.find("panic_") != std::string::npos);

				bool is_i18n = false;
				for (auto const& component : fsys::relative(file, dist_base)) {
					is_i18n |= Lowercase(component.string()) == "i18n";
				}
				if (is_i18n) {
					if (uses_unity) {
						if (!fsys::exists(master)) {
							fsys::create_directory(master);
						}
						// Wait a sec. src is *always* the file from files_vec...
						src = file_str;
						dest = (master / ups_fn).string();
						is_pb = true;

						if (!fsys::exists(src)) {
							std::cout << "Cannot find file for Switch: " << src << std::endl;
					continue;
						}
					}
					else {
						continue;
					}
				}

				if (src.empty()) {
					src = file_str;
					if (!fsys::exists(src)) {
						std::cout << "Does not exist: " << src << std::endl;
						src = (distribution.parent_path() / ups_fn).string();
						if (!fsys::exists(src)) {
							std::cout << "Cannot find file: " << src << std::endl;
						}
					}
				}

				// TODO: Update
				std::string const latest_chapter = "chap2";

				if (!use_private_daily_names && Common::StringContains(file_str, latest_chapter) && false) {
					std::cout << "Skipping latest chapter for public builds" << std::endl;
					continue;
				}

				if (HasPathComponent(fsys::relative(file, dist_base), "game_resident") ||
					normalized_name.starts_with("game_resident")) {
					src = file_str;
					std::cout << "game_resident found: " << file << std::endl;
					fsys::path const gameres = build_platform / "game_resident";
					if (!fsys::exists(gameres)) {
						fsys::create_directory(gameres);
					}

					dest = (gameres / ups_fn).string();
					is_game_resident = true;
				}

				if (normalized_name.find("mapobjname") != std::string::npos ||
					normalized_name.find("map_obj_name") != std::string::npos ||
					HasPathComponent(fsys::relative(file, dist_base), "mapobjname") ||
					HasPathComponent(fsys::relative(file, dist_base), "map_obj_name") || is_trial_file) {
					src = file_str;
					std::cout << "map_obj_name found: " << file << std::endl;
					fsys::path const wrddata = build_platform / "wrd_data";
					if (!fsys::exists(wrddata)) {
						fsys::create_directory(wrddata);
					}

					dest = (wrddata / ups_fn).string();
					is_wrd_data = true;
				}

				if (!is_game_resident && !is_wrd_data && !is_pb) {
					src = file_str;
					std::cout << "wrd file found? " << file << std::endl;
					std::string static const last_revision = "007";
					fsys::path wrdscript = build_platform / "wrd_script";
					if (!fsys::exists(wrdscript)) {
						fsys::create_directory(wrdscript);
					}
					wrdscript = wrdscript / last_revision;
					if (!fsys::exists(wrdscript)) {
						fsys::create_directory(wrdscript);
					}

					dest = (wrdscript / ups_fn).string();
				}

				if (src.empty() || dest.empty()) {
					throw std::runtime_error("Could not determine source and destination for text UPS file: " + file_str);
				}
				fsys::create_directories(fsys::path(dest).parent_path());

				bool copy_res = false;
				try {
					copy_res = fsys::copy_file(src, dest, fsys::copy_options::overwrite_existing);
				}
				catch (fsys::filesystem_error const& ec) {
					throw fsys::filesystem_error("Could not distribute patch", src, dest, ec.code());
				}

				if (copy_res) {
					std::cout << "Copied " << src << " to " << dest << std::endl;
				}
				else {
					throw fsys::filesystem_error("Patch copy did not produce output", src, dest, std::make_error_code(std::errc::io_error));
				}
		}

		if (!no_text) {
			std::cout << "Text: done!" << std::endl;

			// This does NOT copy randomized text from the randomizer
			// because it ONLY COPIES "BAKED"
			// Copy the .txt files from Baked to DGRV3-Daily(-Private)-Text
			// The version is the same as in RunTextTools by default

			// Copy Baked/*.txt into Daily‑Text/<platform>/
			// DAILY only uploads baked text, not randomized text.
			std::string const find_baked = bakedfold.string();
			std::string const copy_baked_to = (baked_destination / platform_name).string();
			Files::CopyRecursive(find_baked, copy_baked_to);
		}

		// Copy Distribute-GFX and Distribute-Font output into the platform build.
		// Unity platforms (Switch/Android) use different folder layouts.

		if (p != Platform::PC && p != Platform::Xbox) {
			// If not PC and Xbox
			if (!no_gfx) {
				std::size_t const gfx_patches = CopyUpsTree(img_dir, build_platform);
				std::cout << "(Switch) Distributed " << gfx_patches << " graphics UPS file(s)." << std::endl;
				std::cout << "(Switch) GFX: Done!" << std::endl;
			}

			if (!no_font) {
				// TODO: Support Unity fonts?
			}

			std::string const platform_internal = build_platform.filename().string();
			DeleteUnneededPlatforms(before_specific, platform_internal);
		}
		else {
			// If PC or Xbox
			if (!no_gfx) {
				std::size_t const gfx_patches = CopyUpsTree(img_dir, build_platform);
				std::cout << "(PC/Xbox) Distributed " << gfx_patches << " graphics UPS file(s)." << std::endl;

				std::cout << "(PC/Xbox) GFX: Done!" << std::endl;
			}

			if (!no_font) {
				std::size_t const font_patches = CopyUpsTree(font_dir, build_platform);
				std::cout << "(PC/Xbox) Distributed " << font_patches << " font UPS file(s)." << std::endl;
				std::cout << "(PC/Xbox) Fonts: Done!" << std::endl;
			}
		}

		// Copy .txt logs into Daily‑Log/<platform>/
		// Copy .spc files into Daily‑SPC/<platform>/
		//
		// DAILY uses CopyFilesWithFilter() to preserve relative paths.

		if (!no_cloud) {
			// Copy the .txt files from the current folder to DGRV3-Daily(-Private)-Log
			Files::CopyFilesWithFilter(cur, cur, copy_log_to / platform_name, ".txt", false);

			// Copy the .txt files from ModifiedFiles to DGRV3-Daily(-Private)-SPC
			fsys::path const spc_target = copy_spc_to / fsys::relative(build_platform, build_fd);
			if (!no_text) CopyOptionalSpcFiles(cur, find_spc, spc_target);
			if (!no_gfx) CopyOptionalSpcFiles(cur, find_spc_gfx, spc_target);
			if (!no_font && p != Platform::Switch) CopyOptionalSpcFiles(cur, find_spc_font, spc_target);
		}

		std::cout << "Renaming folders" << std::endl;

		// Rename Distribute*, ModifiedFiles* folders to include platform name.
		//
		// Example:
		//   Distribute → Distribute-PC
		//   ModifiedFiles → ModifiedFiles-PC
		//
		// This prevents collisions when building multiple platforms in one run.

		try {
			if (std::filesystem::exists(cur / "Distribute")) std::filesystem::rename(cur / "Distribute", cur / ("Distribute-" + platform_name));
			if (std::filesystem::exists(cur / "Distribute-Font")) std::filesystem::rename(cur / "Distribute-Font", cur / ("Distribute-Font-" + platform_name));
			if (std::filesystem::exists(cur / "Distribute-GFX")) std::filesystem::rename(cur / "Distribute-GFX", cur / ("Distribute-GFX-" + platform_name));
			if (std::filesystem::exists(cur / "ModifiedFiles")) std::filesystem::rename(cur / "ModifiedFiles", cur / ("ModifiedFiles-" + platform_name));
			if (std::filesystem::exists(cur / "ModifiedFiles-Font")) std::filesystem::rename(cur / "ModifiedFiles-Font", cur / ("ModifiedFiles-Font-" + platform_name));
			if (std::filesystem::exists(cur / "ModifiedFiles-GFX")) std::filesystem::rename(cur / "ModifiedFiles-GFX", cur / ("ModifiedFiles-GFX-" + platform_name));
		}
		catch (std::filesystem::filesystem_error const& error) {
			std::cerr << "Error while renaming distribution folders: " << error.what() << std::endl;
			return false;
		}

		std::cout << "Done renaming folders" << std::endl;
		return true;
	}

	// IsUnsupportedPlatform()
	// Returns true for platforms DAILY cannot build:
	//
	//   • Android
	//   • iOS
	//   • PS4
	//   • PSVita
	//   • Num (invalid)
	//
	// DAILY removes unsupported platforms before starting the build.

	bool IsUnsupportedPlatform(Platform const& p) {

		bool const ret = p == Platform::Android || p == Platform::iOS || p == Platform::PS4 || p == Platform::PSVita || p == Platform::Num;
		return ret;
	}
}
