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
#include "../Common/Download.h"
#include "../Common/Common.h"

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

	auto const layout = ImageAssets::SelectLayout(Configuration::ConfigMap["UseSwitchConfiguration"],
		Configuration::ConfigMap["UseXboxConfiguration"]);

	if (Cloud::repo_owner.empty() || Cloud::github_username.empty() || Cloud::github_token.empty()) {
		LOG("ERROR: Configure Cloud::repo_owner, github_username, and github_token in Shared/Cloud.h.", HERE, "Adventurer");
		return EXIT_FAILURE;
	}
	GitAuth::SetCredentials(Cloud::github_username, Cloud::github_token);
	std::string const repo_url = VGitUtils::GetActualRepoURL(Cloud::repo_owner, layout.graphics_repository);

	// This is a list of branches that we *don't* want to compile as beta
	// Branches that should never be treated as beta branches.
	// Prevents accidental merging or cloning of protected branches.

	std::vector<std::string> static const taken_branches{
		MAIN_BRANCH,
		MAIN_BRANCH_2,
		"HEAD",
	};

	if (beta) LOG("Trying beta cloning after the default branch checkout...", HERE, "Adventurer");
	auto const clone = VGitUtils::CloneRepository(current_dir, layout.graphics_repository, repo_url, beta, taken_branches);
	if (clone != VGitUtils::CloneResult::Success) {
		if (clone == VGitUtils::CloneResult::BetaFailed) VGitUtils::SaveToFile("vgit_failed.txt", ":(");
		LOG("ERROR: The graphics repository could not be cloned successfully.", HERE, "Adventurer");
		return EXIT_FAILURE;
	}

	if (!Configuration::ConfigMap["FileOnDemand"]) {
		LOG("Downloading the configured base-file repository...", HERE, "Adventurer");
		std::string error;
		auto const source = ImageAssets::ResolveDownloadSource(layout.download_repository, error);
		if (!source) {
			LOG("ERROR: " + error, HERE, "Adventurer");
			return EXIT_FAILURE;
		}
		if (!ImageAssets::DownloadArchive(*source, current_dir / "main.zip")) {
			LOG("ERROR: The configured base-file archive download failed.", HERE, "Adventurer");
			return EXIT_FAILURE;
		}
	}

	LOG("\n", HERE, "Adventurer");
	LOG("Repository cloned!", HERE, "Adventurer");

	Common::WaitExit();
}
