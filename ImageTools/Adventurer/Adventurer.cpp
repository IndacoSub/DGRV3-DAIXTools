// Team DAIX, 2026
// ADVENTURER

// The majority of this code was written between 2020 and 2022

// This tool's purpose is to clone and prepare the graphics repository selected
// in shared configuration for image compilation. When FileOnDemand is off, it
// also retrieves base archives from the separately configured download repo.
// It uses the shared VGit/VGitUtils helpers for Git and branch operations.

#include <iostream>
#include <string>
#include <vector>
#include <filesystem>
#include <fstream>
#include <thread>
#include <chrono>
#include <map>
#include <cstring>

#ifdef _WIN32
#include <Windows.h>
#endif

#include "vgit.h"
#include "vgit_utils.h"

#include "../Common/Config.h"
#include "../Common/Cloud.h"
#include "../Common/Common.h"
#include "../../Shared/GitAuth.h"

bool Clone(std::string const& repo, std::string const& repo_url, bool const& beta, std::vector<std::string> const& blacklist);

int main(int argc, char* argv[]) {

	//return 1;

	// This program does the same thing that "Ropeway" from the Text Tools does

	bool beta = true;

	if (argc > 1) {
		if (strcmp(argv[1], "--beta") == 0) {
			beta = true;
		}
	}

	std::filesystem::path const current_dir = std::filesystem::current_path();
	std::filesystem::path const configfile = current_dir / "ImageConfig.config";

	LOG("Reading config", HERE, "Adventurer");
	Configuration::ReadConfig(configfile);
	Configuration::ViewDebugCurrentConfig();
	LOG("Done reading config", HERE, "Adventurer");

	// Repository name (and also folder)
	std::string repo{};

	// Select which graphics repository to clone depending on platform.
	// Switch uses AB-GFX, while PC/Xbox use the standard GFX repo.

	// Cloud::dl_repo_name determines which ZIP archive is downloaded when FileOnDemand is disabled.
	// It must match the platform-specific graphics repo on GitHub.
	if (Configuration::ConfigMap["UseSwitchConfiguration"]) {
		repo = Cloud::gfx_repo_name_switch;
		Cloud::dl_repo_name = Cloud::dl_repo_name_switch;
	}
	else {
		repo = Cloud::gfx_repo_name_pc;

		// Xbox|PC
		if (Configuration::ConfigMap["UseXboxConfiguration"]) {
			Cloud::dl_repo_name = Cloud::dl_repo_name_xbox;
		}
		else {
			// PC (Steam)
			Cloud::dl_repo_name = Cloud::dl_repo_name_pc;
		}
	}

	// Base files folder
	// Base folder name differs between Switch (base_ab) and other platforms (base_spc).
	// This folder contains the unmodified image assets used for patch generation.
	std::string basefolder{};
	if (Configuration::ConfigMap["UseSwitchConfiguration"]) {
		basefolder = EncryptString("base_ab");
	}
	else {
		basefolder = EncryptString("base_spc");
	}

	std::filesystem::path const dgrv3path = current_dir / repo;

	if (Cloud::repo_owner.empty() || Cloud::github_username.empty() || Cloud::github_token.empty()) {
		LOG("ERROR: Configure Cloud::repo_owner, github_username, and github_token in Shared/Cloud.h.", HERE, "Adventurer");
		return EXIT_FAILURE;
	}
	GitAuth::SetCredentials(Cloud::github_username, Cloud::github_token);
	std::string const repo_url = VGitUtils::GetActualRepoURL(Cloud::repo_owner, repo);

	// This is a list of branches that we *don't* want to compile as beta
	// Branches that should never be treated as beta branches.
	// Prevents accidental merging or cloning of protected branches.

	std::vector<std::string> static const taken_branches{
		MAIN_BRANCH,
		MAIN_BRANCH_2,
		"HEAD",
	};

	// Clone repositories
	// Clone the graphics repository (main + beta branches if enabled).
	// Beta cloning merges multiple branches into a single working tree.

	bool const& res = Clone(repo, repo_url, beta, taken_branches);
	if (!res) {
		return EXIT_FAILURE;
	}

	// If FileOnDemand is disabled, download the entire graphics repository as a ZIP.
	// This bypasses Git and uses GitHub's archive endpoint instead.

	if (!Configuration::ConfigMap["FileOnDemand"]) {

		LOG("Downloading the configured base-file repository...", HERE, "Adventurer");
		std::string const download_owner = Cloud::DownloadRepoOwner();
		std::string const download_username = Cloud::dl_repo_username.empty() ? Cloud::github_username : Cloud::dl_repo_username;
		std::string const download_token = Cloud::dl_repo_token.empty() ? Cloud::github_token : Cloud::dl_repo_token;
		if (download_owner.empty() || Cloud::dl_repo_name.empty() || download_username.empty() || download_token.empty()) {
			LOG("ERROR: Configure the private base-file repository and credentials in Shared/Cloud.h.", HERE, "Adventurer");
			return EXIT_FAILURE;
		}
		GitAuth::SetCredentials(download_username, download_token);
		std::string const download_url = VGitUtils::GetActualRepoURL(download_owner, Cloud::dl_repo_name);
		std::string const download_branch = VGitUtils::GetRemoteDefaultBranch(download_url);
		if (download_branch.empty()) {
			LOG("ERROR: Could not determine the base-file repository's default branch.", HERE, "Adventurer");
			return EXIT_FAILURE;
		}
		std::string const archive_url = "https://github.com/" + download_owner + "/" + Cloud::dl_repo_name +
			"/archive/refs/heads/" + download_branch + ".zip";
		if (GitAuth::RunCurl({ "--fail", "--silent", "--show-error", "--retry", "3", "--retry-delay", "1", "--output", "main.zip", archive_url }) != 0) {
			LOG("ERROR: The configured base-file archive download failed.", HERE, "Adventurer");
			return EXIT_FAILURE;
		}
	}

	LOG("\n", HERE, "Adventurer");
	LOG("Repository cloned!", HERE, "Adventurer");

	Common::WaitExit();
}

bool Clone(std::string const& repo, std::string const& repo_url, bool const& beta, std::vector<std::string> const& blacklist) {

	// merge_branches=true means beta cloning will merge multiple branches
	// into a single working directory instead of keeping them separate.

	constexpr static const bool merge_branches = true;

	// Get the current git version
	if (!VGit::GetGitVersion()) return false;

	// Clones the main branch
	// Always clone the main branch first. Beta branches (if enabled) are merged on top of it.

	if (!VGit::CloneRepositoryMain(repo_url) || !std::filesystem::is_directory(repo)) return false;

	// If we want to use beta stuff
	// Attempt to clone and merge beta branches. If this fails, the tool writes vgit_failed.txt
	// so other tools in the pipeline can detect the failure and abort early.

	if (beta) {
		LOG("Trying beta cloning...", HERE, "Adventurer");
		// If beta failed
		if (!VGitUtils::CloneBeta(merge_branches, repo, repo_url, blacklist)) {
			LOG("\n", HERE, "Adventurer");
			LOG("ERROR: The repository couldn't be cloned successfully!", HERE, "Adventurer");
			LOG("\n", HERE, "Adventurer");

			// Save to file that it failed, so that we may exit early
			VGitUtils::SaveToFile("vgit_failed.txt", ":(");

			return false;
		}
	}

	// If main clone succeeded (and beta clone if enabled), return success.

	return true;
}
