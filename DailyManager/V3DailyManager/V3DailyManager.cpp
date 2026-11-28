// Team DAIX, 2026
// V3DAILYMANAGER — DAILY BUILD AUTOMATION SYSTEM
//
// The majority of this code was written between 2020 and 2022
//
// This tool's purpose is:
// V3DailyManager is a completely separate automation pipeline from DAIXTOOLS.
// It acts as a CI/CD system for Danganronpa V3 modding, performing DAILY
// automated builds across multiple platforms.
//
// V3DailyManager handles:
//
//   • Argument parsing and build‑mode selection
//   • Safe‑mode checks to prevent accidental execution in dirty folders
//
//   • Git authentication using credentials configured in Shared/Cloud.h
//   • Cloning the configured DAILY, toolchain, text, graphics, font, and
//     publication repositories, which may be private
//
//   • Running external toolchains (NOT part of Daily):
//         - TextTools (StackedBooks)
//         - ImageTools (Pianist)
//         - FontTools (Monokuma)
//
//   • Multi‑platform distribution:
//         - PC
//         - Switch (Unity)
//         - Xbox
//         - PS4 / PSVita (unsupported)
//         - Android / iOS (unsupported)
//
//     This includes:
//         - Reconstructing platform‑specific game folder structures
//         - Copying .ups patches into correct game_resident / wrd_data / wrd_script folders
//         - Copying baked text into Daily‑Text
//         - Copying logs into Daily‑Log
//         - Copying SPC files into Daily‑SPC
//         - Copying GFX and font output into platform builds
//         - Cleaning unneeded Unity folders
//         - Renaming Distribute/ModifiedFiles folders per platform
//
//   • Cloud upload of patches, text, logs, and SPCs:
//         - Commit
//         - Tag creation (YYYY.MM.DD)
//         - Push to each repository's detected default branch
//
//   • Build timing, version stamping, and metadata generation
//   • Writing URL files for external automation
//
// ---------------------------------------------------------------------------
// *** EXTREMELY IMPORTANT WARNING ***
//
// V3DailyManager refuses to start in a non-empty launch folder unless --unsafe
// is specified. Build work happens in a dedicated DAILY-Staging subfolder.
// Staging cleanup checks its owner marker and visits named build outputs.
// Some lower-level delete helpers remove a whole path supplied by their caller.
//
// DAILY MUST ONLY be run inside:
//     • an EMPTY folder,
//     • OR a folder containing ONLY the DAILY executables,
//     • unless the user explicitly provides the --unsafe flag.
//
// Keep this launch-folder check enabled for normal runs. In particular, do not
// start the manager from a Downloads folder containing unrelated files.
//
// --unsafe only bypasses the launch-folder check; it does not broaden cleanup.
// ---------------------------------------------------------------------------
//
// DAILY does not compile anything itself — it simply *runs* external tools,
// organizes their output, and publishes the results to GitHub.
//
// This file contains the main orchestration logic for the entire DAILY pipeline.

#include <iostream>
#include <filesystem>
#include <string>
#include <iomanip>
#include <chrono>
#include <array>
#include <algorithm>
#include <cctype>
#include <set>
#include <thread>
#include <unordered_set>
#include <fstream>
#include <stdexcept>
#include <cstdlib>

#include "vgit_utils.h"

#include "remote.h"
#include "common.h"
#include "files.h"
#include "process.h"
#include "distribution.h"
#include "../../Shared/GitAuth.h"

inline bool any_arg = false;

void HandleArgs(std::vector<std::string> const& arg_list);
int Start(int argc, char** argv);

namespace {
	bool IsRepositorySegment(std::string const& value) {
		if (value.empty() || value == "." || value == ".." || value.front() == '-') return false;
		return std::all_of(value.begin(), value.end(), [](unsigned char c) {
			return std::isalnum(c) || c == '-' || c == '_' || c == '.';
		});
	}

	bool IsManagerOwnedStagingPath(fsys::path const& path, fsys::path const& launch_dir) {
		std::error_code ec;
		fsys::path const relative = fsys::relative(path, launch_dir, ec);
		if (ec || relative.empty() || *relative.begin() != "DAILY-Staging") return false;
		fsys::path const stage_root = launch_dir / "DAILY-Staging";
		for (auto const& entry : fsys::directory_iterator(stage_root, ec)) {
			if (ec || !entry.is_directory()) continue;
			std::error_code rel_ec;
			fsys::path const stage_relative = fsys::relative(path, entry.path(), rel_ec);
			if (!rel_ec && !stage_relative.empty() && *stage_relative.begin() != ".." &&
				fsys::exists(entry.path() / ".v3daily-staging-owner")) return true;
		}
		return false;
	}

	bool IsAllowedDailyRuntimeFile(fsys::path const& path, fsys::path const& launch_dir, fsys::path const& executable) {
		std::error_code ec;
		fsys::path const absolute_path = fsys::weakly_canonical(path, ec);
		if (!ec && !executable.empty() && absolute_path == executable) return true;
		if (path.parent_path() != launch_dir) return false;
		static std::unordered_set<std::string> const runtime_files{
			"V3DailyManager.exe", "_V3DailyManager.exe", "V3DMGUI.exe", "7za.exe", "ups.exe",
			"V3ImageUnpacker.exe", "V3FontUnpacker.exe", "D3DCompiler_47_cor3.dll", "PenImc_cor3.dll",
			"PresentationNative_cor3.dll", "vcruntime140_cor3.dll", "wpfgfx_cor3.dll"
		};
		return runtime_files.contains(path.filename().string());
	}

	fsys::path MakeDailyStagingDirectory(fsys::path const& launch_dir) {
		fsys::path const staging_root = launch_dir / "DAILY-Staging";
		fsys::create_directories(staging_root);
		for (int attempt = 0; attempt < 5; ++attempt) {
			auto const stamp = std::chrono::high_resolution_clock::now().time_since_epoch().count();
			fsys::path const stage = staging_root / std::to_string(stamp + attempt);
			std::error_code ec;
			if (!fsys::create_directory(stage, ec)) continue;
			std::ofstream marker(stage / ".v3daily-staging-owner", std::ios::out | std::ios::trunc);
			if (!marker) {
				fsys::remove(stage, ec);
				throw std::runtime_error("Could not mark DAILY staging directory: " + stage.string());
			}
			marker << "V3DailyManager staging directory\n";
			marker.close();
			if (!marker) {
				fsys::remove_all(stage, ec);
				throw std::runtime_error("Could not write DAILY staging ownership marker: " + stage.string());
			}
			return stage;
		}
		throw std::runtime_error("Could not create a unique DAILY staging directory under " + staging_root.string());
	}
}

int main(int argc, char** argv) {

	bool has_args = argc > 1;
	std::vector<std::string> arg_list{};

	try {
		if (has_args) {
			for (int i = 1; i < argc; i++) {
				arg_list.emplace_back(argv[i]);
			}

		// HandleArgs processes all flags such as:
		//   --pc, --switch, --xbox, --text-only, --gfx-only, --font-only,
		//   --no-text, --no-gfx, --no-font, --no-cloud,
		//   --text-config, --gfx-config, --font-config, --repo-owner, --base-repo,
		//   --public, --repo-owner, --base-repo, --unsafe, --gui, --all
		//
		// These flags determine what DAILY will build and upload.

			HandleArgs(arg_list);
			if (!any_arg) {
				throw std::invalid_argument("No recognized arguments were provided.");
			}
		}

	if (!any_arg) {
		std::this_thread::sleep_for(std::chrono::seconds(4));
		std::cout << "Ok then..." << std::endl;
	}

	if (no_text && no_gfx && no_font) {
		std::cout << "Contradicting arguments!" << std::endl;
		return EXIT_FAILURE;
	}

	std::cout << std::endl;

		return Start(argc, argv);
	}
	catch (std::exception const& error) {
		std::cerr << "DAILY failed: " << error.what() << std::endl;
		return EXIT_FAILURE;
	}
}

// HandleArgs interprets all command‑line flags and sets global state:
//
//   • the selected Daily repository name set
//   • build_platforms (PC, Switch, Xbox, etc.)
//   • no_text / no_gfx / no_font
//   • no_cloud
//   • specific_*_config overrides
//   • safe_mode / gui mode
//
// DAILY uses these flags to determine which pipelines to run and which
// repositories to upload to.

void HandleArgs(std::vector<std::string> const& arg_list) {
	bool any_arg_found = false;

	for (size_t i = 0; i < arg_list.size(); ++i) {
		const std::string& arg = arg_list[i];

		// next_arg_available retrieves the next argument if it is not another flag.
		// Used for config overrides like --text-config <file>.

		auto next_arg_available = [&](std::string& out) -> bool {
			if (i + 1 < arg_list.size() && !Common::StringStartsWith(arg_list[i + 1], "--")) {
				out = arg_list[++i]; // consume next
				return true;
			}
			return false;
		};

		if (arg == "--public") {
			use_private_daily_names = false;
			any_arg_found = true;
		}
		else if (arg == "--pc") {
			build_platforms.push_back(Platform::PC);
			any_arg_found = true;
		}
		else if (arg == "--switch") {
			build_platforms.push_back(Platform::Switch);
			any_arg_found = true;
		}
		else if (arg == "--xbox") {
			build_platforms.push_back(Platform::Xbox);
			any_arg_found = true;
		}
		else if (arg == "--psvita") {
			build_platforms.push_back(Platform::PSVita);
			any_arg_found = true;
		}
		else if (arg == "--ps4") {
			build_platforms.push_back(Platform::PS4);
			any_arg_found = true;
		}
		else if (arg == "--android") {
			build_platforms.push_back(Platform::Android);
			any_arg_found = true;
		}
		else if (arg == "--ios") {
			build_platforms.push_back(Platform::iOS);
			any_arg_found = true;
		}
		else if (arg == "--all") {
			all_platforms = true;
			any_arg_found = true;
		}
		else if (arg == "--text-only") {
			no_gfx = true;
			no_font = true;
			any_arg_found = true;
			std::cout << "Text: " << (no_text ? "false" : "true") << "\n";
			std::cout << "GFX: " << (no_gfx ? "false" : "true") << "\n";
			std::cout << "Font: " << (no_font ? "false" : "true") << "\n";
		}
		else if (arg == "--gfx-only") {
			no_text = true;
			no_font = true;
			any_arg_found = true;
			std::cout << "Text: " << (no_text ? "false" : "true") << "\n";
			std::cout << "GFX: " << (no_gfx ? "false" : "true") << "\n";
			std::cout << "Font: " << (no_font ? "false" : "true") << "\n";
		}
		else if (arg == "--font-only") {
			no_text = true;
			no_gfx = true;
			any_arg_found = true;
			std::cout << "Text: " << (no_text ? "false" : "true") << "\n";
			std::cout << "GFX: " << (no_gfx ? "false" : "true") << "\n";
			std::cout << "Font: " << (no_font ? "false" : "true") << "\n";
		}
		else if (arg == "--no-text") {
			no_text = true;
			any_arg_found = true;
			std::cout << "Text: " << (no_text ? "false" : "true") << "\n";
		}
		else if (arg == "--no-gfx") {
			no_gfx = true;
			any_arg_found = true;
			std::cout << "GFX: " << (no_gfx ? "false" : "true") << "\n";
		}
		else if (arg == "--no-font") {
			no_font = true;
			any_arg_found = true;
			std::cout << "Font: " << (no_font ? "false" : "true") << "\n";
		}
		else if (arg == "--no-cloud") {
			no_cloud = true;
			any_arg_found = true;
			std::cout << "Cloud: " << (no_cloud ? "false" : "true") << "\n";
		}
		else if (arg == "--text-config") {
			std::string val;
			if (next_arg_available(val)) {
				specific_text_config = val;
				std::cout << "Text Config: " << val << "\n";
			}
			else {
				throw std::invalid_argument("--text-config requires a directory name.");
			}
			any_arg_found = true;
		}
		else if (arg == "--gfx-config") {
			std::string val;
			if (next_arg_available(val)) {
				specific_gfx_config = val;
				std::cout << "GFX Config: " << val << "\n";
			}
			else {
				throw std::invalid_argument("--gfx-config requires a directory name.");
			}
			any_arg_found = true;
		}
		else if (arg == "--font-config") {
			std::string val;
			if (next_arg_available(val)) {
				specific_font_config = val;
				std::cout << "Font Config: " << val << "\n";
			}
			else {
				throw std::invalid_argument("--font-config requires a directory name.");
			}
			any_arg_found = true;
		}
		else if (arg == "--repo-owner") {
			std::string value;
			if (!next_arg_available(value) || !IsRepositorySegment(value)) {
				throw std::invalid_argument("--repo-owner requires a valid GitHub owner name.");
			}
			repo_owner = value;
			std::cout << "Repository owner: " << repo_owner << "\n";
			any_arg_found = true;
		}
		else if (arg == "--base-repo") {
			std::string value;
			if (!next_arg_available(value) || !IsRepositorySegment(value)) {
				throw std::invalid_argument("--base-repo requires a valid repository name.");
			}
			base_repo_name = value;
			std::cout << "Base assets repository: " << base_repo_name << "\n";
			any_arg_found = true;
		}
		else if (arg == "--gui") {
			has_gui = true;
			any_arg_found = true;
		}
		else if (arg == "--unsafe") {
			safe_mode = false;
			any_arg_found = true;
		}
		else {
			throw std::invalid_argument("Unknown argument: " + arg);
		}
	}

	if (!any_arg_found) {
		std::cout << "No args found / recognized? Are you sure?\n";
		any_arg = false;
	}
	else {
		any_arg |= any_arg_found;
	}
}



int Start(int argc, char** argv) {
	// DAILY begins here.
// Determine the launch/staging directories and the configured toolchain repo.

	// Git authentication is supplied by GitAuth from Shared/Cloud.h credentials.
	// Tools repository name (and also folder)
	const std::string tools_repo_name = Cloud::daily_tools_repo_name;

// Determine which configured DAILY repository names to use based on the
// selected private/public naming set.

	// Patches repository name (and also folder)
	const std::string upload_patches_repo_name = use_private_daily_names ? Cloud::daily_patches_repo_name : Cloud::daily_alt_patches_repo_name;

	// Text repository name (and also folder)
	const std::string upload_text_repo_name = use_private_daily_names ? Cloud::daily_text_repo_name : Cloud::daily_alt_text_repo_name;

	// Log repository name (and also folder)
	const std::string upload_log_repo_name = use_private_daily_names ? Cloud::daily_log_repo_name : Cloud::daily_alt_log_repo_name;

	// SPC repository name (and also folder)
	const std::string upload_spc_repo_name = use_private_daily_names ? Cloud::daily_spc_repo_name : Cloud::daily_alt_spc_repo_name;

	// This is a list of branches that we *don't* want to compile as beta
	// taken_branches lists branches that DAILY should never treat as beta builds.

	std::vector<std::string> static const taken_branches{
		MAIN_BRANCH_2,
		"HEAD",
	};

	// TODO: settings namespaces
	std::string const version = "V3DailyManager v2.3";

	std::cout << version << std::endl;
	std::cout << std::endl;

	auto const time_start = std::chrono::system_clock::now();

	// Basically login automatically
	std::string const tools_repo_url = VGitUtils::GetActualRepoURL(repo_owner, tools_repo_name);
	std::string const repo_url_upload_patches = VGitUtils::GetActualRepoURL(repo_owner, upload_patches_repo_name);
	std::string const repo_url_upload_text = VGitUtils::GetActualRepoURL(repo_owner, upload_text_repo_name);
	std::string const repo_url_upload_log = VGitUtils::GetActualRepoURL(repo_owner, upload_log_repo_name);
	std::string const repo_url_upload_spc = VGitUtils::GetActualRepoURL(repo_owner, upload_spc_repo_name);

	std::cout << "Selected \"Daily\" repositories: " <<
		upload_patches_repo_name << " / " << upload_text_repo_name << " / " << upload_log_repo_name << " / " << upload_spc_repo_name << std::endl;
	std::cout << std::endl;

	// Add new platforms manually if needed

	// If --all was specified, include every supported platform.
	// Otherwise default to PC if none were specified.

	if (all_platforms) {
		build_platforms.push_back(Platform::PC);
		build_platforms.push_back(Platform::Switch);
		build_platforms.push_back(Platform::Xbox);
		build_platforms.push_back(Platform::PSVita);
		build_platforms.push_back(Platform::PS4);
		build_platforms.push_back(Platform::Android);
		build_platforms.push_back(Platform::iOS);
	}
	else {
		if (build_platforms.empty()) {
			build_platforms.push_back(Platform::PC);
		}
	}

	// Deduplicate and sort platform list.
	if (build_platforms.size() > 1) {
		std::sort(build_platforms.begin(), build_platforms.end());

		std::set<Platform> s{};
		for (int i = 0; i < build_platforms.size(); i++) {
			s.insert(build_platforms[i]);
		}
		build_platforms.clear();
		build_platforms.assign(s.begin(), s.end());
	}

	std::cout << "--------------------------------------" << std::endl;

	std::cout << "Text: " << (no_text ? "false" : "true") << "\n";
	std::cout << "GFX: " << (no_gfx ? "false" : "true") << "\n";
	std::cout << "Font: " << (no_font ? "false" : "true") << "\n";

	std::cout << "Attempted build platform(s):" << std::endl;
	for (auto const& platform : build_platforms) {
		std::cout << Process::GetPlatformName(platform) << std::endl;
	}
	std::cout << std::endl;

	for (std::size_t index = build_platforms.size(); index > 0; --index) {
		std::size_t const platform_index = index - 1;
		Platform const p = build_platforms[platform_index];
		bool const is_unsupported = Distribution::IsUnsupportedPlatform(p);
		// Remove unsupported platforms (e.g., ones not implemented yet).

		if (is_unsupported) {
			std::cout << "Removed platform " << Process::GetPlatformName(p) << " as it is not supported." << std::endl;
			build_platforms.erase(build_platforms.begin() + static_cast<std::ptrdiff_t>(platform_index));
		}
	}

	if (build_platforms.size() <= 0) {
		std::cout << "No supported version(s) found!" << std::endl;
		return EXIT_FAILURE;
	}

	fsys::path const launch_dir = fsys::current_path();
	std::error_code executable_error;
	fsys::path executable = fsys::weakly_canonical(fsys::absolute(argv[0]), executable_error);
	if (executable_error) executable.clear();
	if (safe_mode) {
		bool safe_directory = true;
		for (auto it = fsys::recursive_directory_iterator(launch_dir); it != fsys::recursive_directory_iterator(); ++it) {
			if (it->path() == launch_dir / "DAILY-Staging") continue;
			if (IsManagerOwnedStagingPath(it->path(), launch_dir)) {
				if (it->is_directory()) it.disable_recursion_pending();
				continue;
			}
			if (it->is_directory() || !IsAllowedDailyRuntimeFile(it->path(), launch_dir, executable)) {
				safe_directory = false;
				std::cout << "Unrecognized entry in launch directory: " << it->path() << std::endl;
				break;
			}
		}
		if (!safe_directory) {
			std::cerr << "Refusing to start: the launch directory contains files outside the DAILY runtime. "
				"Run V3DailyManager from a clean working folder or use --unsafe." << std::endl;
			return EXIT_FAILURE;
		}
	}
	if (repo_owner.empty()) {
		throw std::runtime_error("Set Cloud::repo_owner in Shared/Cloud.h or pass --repo-owner.");
	}
	if (Cloud::github_username.empty() || Cloud::github_token.empty()) {
		throw std::runtime_error("Set Cloud::github_username and Cloud::github_token in Shared/Cloud.h to access private repositories.");
	}
	GitAuth::SetCredentials(Cloud::github_username, Cloud::github_token);

	fsys::path const current_dir = MakeDailyStagingDirectory(launch_dir);
	fsys::current_path(current_dir);
	fsys::path const where = current_dir / tools_repo_name;
	std::cout << "Safe mode: " << (safe_mode ? "on" : "off") << " (isolated staging: " << current_dir << ")" << std::endl;

	std::cout << std::endl;
	std::cout << "Final build platform(s):" << std::endl;
	for (auto const& platform : build_platforms) {
		std::cout << Process::GetPlatformName(platform) << std::endl;
	}
	std::cout << std::endl;

// Remove the previous tool checkout from the owned staging directory.
	Files::DeleteEverything(where, current_dir);

// Clone the configured toolchain repository.
	if (!Remote::Clone(tools_repo_name, tools_repo_url, current_dir, true, taken_branches)) {
		throw std::runtime_error("Could not clone or prepare the configured toolchain repository.");
	}
	if (!Process::ValidatePlatformConfigurations(where, build_platforms)) {
		throw std::runtime_error("One or more tool configurations do not match the selected platforms.");
	}

	std::string const build_folder = "LatestAutomaticBuild";
	fsys::path const mdis = current_dir / "Distribute";
	fsys::path const build_fd = (current_dir / upload_patches_repo_name) / build_folder;
	fsys::path const autov3 = (current_dir / "autov3.txt");

	bool static constexpr force_update = true;

	// If force_update is false, DAILY checks whether TextTools needs to run.
	// This is a lightweight optimization for PC builds.

	if (!force_update) {
		// PC is default as long as nobody complains
		Platform const default_platform = build_platforms.size() <= 0 ? Platform::PC : build_platforms[0];

		std::cout << std::endl;
		std::cout << "Building platform " << Process::GetPlatformName(default_platform) << " first." << std::endl;
		std::cout << std::endl;

		if (!no_text) {
			// Run TextTools for the default selected platform.
			Process::RunTextTools(where, current_dir, default_platform);
		}
		else {
			std::cout << "The no-text flag is active, what am I supposed to do?" << std::endl;
			return EXIT_FAILURE;
		}
	}

// Clone the configured patches repository.
	if (!Remote::Clone(upload_patches_repo_name, repo_url_upload_patches, current_dir, false, {})) {
		throw std::runtime_error("Could not clone the Daily patches repository.");
	}

	// If it doesn't exist, create the "LatestAutomaticBuild" folder
	if (!fsys::exists(build_fd)) {
		fsys::create_directory(build_fd);
	}

	// Shouldn't this also be done for the graphics and fonts?
	// AFAIK they use different folders
// Collect .ups files from the Distribute folder produced by the toolchain.
	// DAILY compares these against the Daily repository to detect changes.

	std::vector<std::string> modifiedups_vec{};
	if (fsys::exists(mdis)) {
		for (auto const& file : fsys::recursive_directory_iterator(mdis)) {
			std::string extension = file.path().extension().string();
			std::transform(extension.begin(), extension.end(), extension.begin(),
				[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			if (file.is_regular_file() && extension == ".ups") {
				modifiedups_vec.push_back(file.path().string());
			}
		}
	}

// Check if any .ups files differ from the prior DAILY build.

	bool const has_changes = force_update ? true : Files::CheckDifferent(build_fd, modifiedups_vec);

	std::stringstream info{};
	std::uint64_t process_sec_n = 0;
	std::uint64_t process_min_n = 0;
	std::chrono::system_clock::time_point process_time_end{};
	std::chrono::seconds process_sec{};

	// If no differences are found and force_update is false,
	// DAILY exits early to avoid unnecessary builds.
	if (!has_changes) {
		std::cout << "Nothing new, nothing to do." << std::endl;
		std::cout << "Returning (exiting)" << std::endl;
		return EXIT_SUCCESS;
	}

	if (!force_update) {
		std::cout << "Found different files, compiling and distributing!" << std::endl;
	}

	info << " | ";
	info << version;
	info << " | ";
	info << "Platform(s): ";

#ifndef _WIN32
	Common::executeBatch("chmod -R +x *");
#endif

	fsys::path const find_baked = (current_dir / "Baked");
	fsys::path const copy_baked_to = (current_dir / upload_text_repo_name);
	fsys::path const copy_log_to = (current_dir / upload_log_repo_name);
	fsys::path const find_spc = (current_dir / "ModifiedFiles");
	fsys::path const find_spc_font = (current_dir / "ModifiedFiles-Font");
	fsys::path const find_spc_gfx = (current_dir / "ModifiedFiles-GFX");
	fsys::path const copy_spc_to = (current_dir / upload_spc_repo_name);

	// Clone Daily text/log/SPC repositories if cloud upload is enabled.

	if (!no_text) {
		if (!no_cloud) {
			// Clone the configured text repository.
			if (!Remote::Clone(upload_text_repo_name, repo_url_upload_text, current_dir, false, {})) {
				throw std::runtime_error("Could not clone the Daily text repository.");
			}
		}
	}

	if (!no_cloud) {
		// Clone the configured log repository.
		if (!Remote::Clone(upload_log_repo_name, repo_url_upload_log, current_dir, false, {})) {
			throw std::runtime_error("Could not clone the Daily log repository.");
		}

		// Clone the configured SPC repository.
		if (!Remote::Clone(upload_spc_repo_name, repo_url_upload_spc, current_dir, false, {})) {
			throw std::runtime_error("Could not clone the Daily SPC repository.");
		}
	}

	// THIS IS THE PART WHERE IT COMPILES FOR MULTIPLE PLATFORMS

	// For each selected platform, run Distribution::DistributeFiles.
	// This copies baked text, logs, SPCs, GFX, and font patches into the
	// appropriate Daily repositories.
	//
	// DAILY does NOT compile anything itself — it only distributes output
	// produced by external toolchains.

	int i = -1;
	for (auto const& cur_platform : build_platforms) {
		i++;
		if (!Distribution::DistributeFiles(cur_platform, build_fd, current_dir, current_dir / "Distribute-GFX", current_dir / "Distribute-Font", where, repo_owner, base_repo_name, mdis, find_baked, copy_baked_to, copy_log_to, find_spc, copy_spc_to, find_spc_gfx, find_spc_font)) {
			throw std::runtime_error("Distribution failed for " + Process::GetPlatformName(cur_platform));
		}
		// Avoid saying "All", say each one individually
		auto pname = Process::GetPlatformName(cur_platform);
		std::cout << pname << " DONE" << std::endl;
		info << pname;
		if (i < build_platforms.size() - 1) {
			info << ", ";
		}
	}

	// HERE, IT ALREADY COMPILED FOR ALL PLATFORMS

	std::cout << "Distribution done!" << std::endl;

	// Remove folders that should not be uploaded (x64, V3DailyManager, Release).

	if (fsys::exists(current_dir / upload_patches_repo_name / "x64")) {
		fsys::remove_all(current_dir / upload_patches_repo_name / "x64");
	}

	if (fsys::exists(current_dir / upload_patches_repo_name / "V3DailyManager")) {
		fsys::remove_all(current_dir / upload_patches_repo_name / "V3DailyManager");
	}

	if (fsys::exists(current_dir / upload_patches_repo_name / "Release")) {
		fsys::remove_all(current_dir / upload_patches_repo_name / "Release");
	}

	Files::DeleteUPSNormals(current_dir / upload_patches_repo_name);

#ifndef _WIN32
	Common::executeBatch("chmod -R +x *");
#endif

	process_time_end = std::chrono::system_clock::now();
	process_sec = std::chrono::duration_cast<std::chrono::seconds>(process_time_end - time_start);
	process_sec_n = process_sec.count();
	process_min_n = static_cast<std::uint64_t>(static_cast<float>(process_sec_n) / 60.0f);
	for (int j = 0; j < process_min_n; j++) {
		process_sec_n -= 60;
	}

	// Upload patches, text, logs, and SPCs to their respective Daily repositories.
	// UploadToCloud performs commit + push + tag creation.

	bool specifically_no_upload = false;


	if (!no_cloud && !specifically_no_upload) {
		std::vector<std::string> published_repositories;
		auto publish = [&](std::string const& repository) {
			try {
				if (!Remote::UploadToCloud(current_dir, repository, info.str(), repo_owner,
					upload_patches_repo_name, upload_text_repo_name, upload_log_repo_name)) {
					throw std::runtime_error("Upload operation returned failure for " + repository);
				}
				published_repositories.push_back(repository);
			}
			catch (std::exception const& error) {
				if (published_repositories.empty()) throw;
				std::string previously_published;
				for (auto const& item : published_repositories) {
					if (!previously_published.empty()) previously_published += ", ";
					previously_published += item;
				}
				throw std::runtime_error("Partial publication: failed on " + repository + " after publishing " +
					previously_published + ". " + error.what());
			}
		};

		std::cout << "Uploading patches..." << std::endl;
		publish(upload_patches_repo_name);
		if (!no_text) {
			std::cout << "Uploading text..." << std::endl;
			publish(upload_text_repo_name);
		}
		std::cout << "Uploading logs..." << std::endl;
		publish(upload_log_repo_name);
		std::cout << "Uploading SPCs..." << std::endl;
		publish(upload_spc_repo_name);
		std::cout << "Uploaded!" << std::endl;
	}
	else {
		std::cout << "No cloud" << std::endl;
	}

	// Write the final GitHub URLs for patches/text/log/SPC into text files.
	// These are used by external automation or user scripts.

	std::ofstream patches_txt_url(current_dir / "patches_url.txt", std::ios::out | std::ios::app);
	patches_txt_url << (no_cloud ? "Unavailable" : VGitUtils::GetActualRepoURL(repo_owner, upload_patches_repo_name) + "/tags/") << std::endl;
	patches_txt_url.close();

	std::ofstream text_txt_url(current_dir / "text_url.txt", std::ios::out | std::ios::app);
	text_txt_url << (no_cloud ? "Unavailable" : VGitUtils::GetActualRepoURL(repo_owner, upload_text_repo_name) + "/tags/") << std::endl;
	text_txt_url.close();

	std::ofstream log_txt_url(current_dir / "log_url.txt", std::ios::out | std::ios::app);
	log_txt_url << (no_cloud ? "Unavailable" : VGitUtils::GetActualRepoURL(repo_owner, upload_log_repo_name) + "/tags/") << std::endl;
	log_txt_url.close();

	std::ofstream spc_txt_url(current_dir / "spc_url.txt", std::ios::out | std::ios::app);
	spc_txt_url << (no_cloud ? "Unavailable" : VGitUtils::GetActualRepoURL(repo_owner, upload_spc_repo_name) + "/tags/") << std::endl;
	spc_txt_url.close();

	auto const total_time_end = std::chrono::system_clock::now();
	auto const total_sec = std::chrono::duration_cast<std::chrono::seconds>(total_time_end - time_start);
	std::uint64_t total_sec_n = total_sec.count();
	std::uint64_t const total_min_n = static_cast<std::uint64_t>(static_cast<float>(total_sec_n) / 60.0f);
	for (int j = 0; j < total_min_n; j++) {
		total_sec_n -= 60;
	}

	auto const upload_time_end = (total_time_end - process_time_end);
	auto const upload_sec = std::chrono::duration_cast<std::chrono::seconds>(upload_time_end);
	std::uint64_t upload_sec_n = upload_sec.count();
	std::uint64_t const upload_min_n = static_cast<std::uint64_t>(static_cast<float>(upload_sec_n) / 60.0f);
	for (int j = 0; j < upload_min_n; j++) {
		upload_sec_n -= 60;
	}

	std::cout << std::endl;
	std::cout << "Everything took " << total_min_n << " minutes " << " and " << total_sec_n << " seconds:" << std::endl;
	std::cout << "Processing took " << process_min_n << " minutes " << " and " << process_sec_n << " seconds!" << std::endl;
	std::cout << "Uploading took " << upload_min_n << " minutes " << " and " << upload_sec_n << " seconds!" << std::endl;
	std::cout << std::endl;
	std::cout << "Done :)" << std::endl;

	if (fsys::exists(autov3)) {
		fsys::remove(autov3);
	}
	return EXIT_SUCCESS;
}
