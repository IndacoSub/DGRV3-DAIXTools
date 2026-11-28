// Team DAIX, 2026
// ROPEWAY

// The majority of this code was written between 2020 and 2022

// This tool's purpose is to clone the configured text repository and prepare
// its comparison copy and selected branches using the names in Shared/Cloud.h.
// It can also merge eligible beta branches when enabled by configuration or
// the --beta argument. Git operations use the shared VGit/VGitUtils helpers.

#include <iostream>
#include <string>
#include <vector>
#include <filesystem>
#include <fstream>
#include <thread>
#include <chrono>
#include <map>

#ifdef _WIN32
#include <Windows.h>
#endif

#include "../Common/Config.h"
#include "../Common/Common.h"
#include "../../Shared/Cloud.h"

#include "vgit.h"
#include "vgit_utils.h"

bool Clone(std::string const& repo, std::string const& repo_url, std::string const& repo_en, bool const& beta, std::vector<std::string> const& blacklist);

int main(int argc, char* argv[]) {

	// Force beta: allows you to merge branches that aren't in the backlist
	bool force_beta = false;

	std::vector<std::string> args(argv, argv + argc);

	// '--beta' overrides config and forces branch merging even if normally disabled.
	if (argc > 0) {
		if (std::any_of(args.begin(), args.end(), [](std::string const& arg) -> bool {return Common::StringContains(arg, "--beta"); })) {
			force_beta = true;
		}
	}

	if (Cloud::repo_owner.empty() || Cloud::github_username.empty() || Cloud::github_token.empty()) {
		LOG("ERROR: Configure Cloud::repo_owner, github_username, and github_token in Shared/Cloud.h.", HERE, "Ropeway");
		VGitUtils::SaveToFile("vgit_failed.txt", ":(");
		return EXIT_FAILURE;
	}
	GitAuth::SetCredentials(Cloud::github_username, Cloud::github_token);

	// The pipeline uses the repository folder names configured in Shared/Cloud.h.
	
	// Repository name (and also folder)
	const std::string repo = Cloud::text_repo_name;

	// English branch folder
	const std::string repo_en = Cloud::text_repo_en_name;

	std::filesystem::path const current_dir = std::filesystem::current_path();
	std::filesystem::path const dgrv3path = current_dir / repo;
	std::filesystem::path const configfile = current_dir / "TextConfig.config";

	// REMEMBER TO INCREMENT THIS EVERY UPDATE
	LOG("Ropeway v2.6", HERE, "Ropeway");
	LOG("Changelog: Optimizations", HERE, "Ropeway");

	LOG("Reading config", HERE, "Ropeway");
	Configuration::ReadConfig(configfile);
	Configuration::ViewDebugCurrentConfig();
	LOG("Done reading config", HERE, "Ropeway");

	std::string const repo_url = VGitUtils::GetActualRepoURL(Cloud::repo_owner, repo);

	// This is a list of branches that we *don't* want to compile as beta (so we completely ignore them)
	// Including MAIN_BRANCH and not MAIN_BRANCH_2 is fine
	// as a branch can only have one main branch
	// and not two, and the program later
	// checks the number of taken branches
	// so don't add the main/master branch
	// if it's already there
	std::vector<std::string> static const taken_branches{
		MAIN_BRANCH,
		MAIN_BRANCH_2,
		"HEAD",
		"english",
		"french",
		"japanese",
		"switch-jp",
		"switch-en",
		"mobile",
		"xbox",
	};

	// Clone repositories
	// Perform the full cloning workflow: English branch → main branch → optional beta merge.
	bool const& res = Clone(repo, repo_url, repo_en, Configuration::ConfigMap["CloneBetas"] || force_beta, taken_branches);
	if (!res) {
		return EXIT_FAILURE;
	}

	LOG("\n", HERE, "Ropeway");
	LOG("Translated repository cloned!", HERE, "Ropeway");
	LOG("\n", HERE, "Ropeway");

	Common::WaitExit();
}

bool Clone(std::string const& repo, std::string const& repo_url, std::string const& repo_en, bool const& beta, std::vector<std::string> const& blacklist) {

	// I have no idea of merge_branches' purpose since we also have the "beta" in the arguments
	constexpr static const bool merge_branches = true;

	// The English branch is cloned first and used as the baseline for comparison.

	static const std::string compare_with = EncryptString("english");

	// Get the current git version
	if (!VGit::GetGitVersion()) return false;

	// Clones the english branch first
	if (!VGit::CloneRepositoryBranch(repo_url, compare_with) || !std::filesystem::is_directory(repo)) return false;

	/*
	// Renames the current clone to the configured comparison-folder name.
	VGitUtils::RenameFolder(repo, repo_en);
	*/
	// Duplicate the English branch into a separate folder for later patching and comparison.


	if (!VGitUtils::CopyFolder(repo, repo_en)) return false;

	// Switch the original clone to the detected default branch before beta merging.

	std::string default_branch = VGitUtils::GetDefaultBranch(repo);
	if (default_branch.empty()) default_branch = VGitUtils::GetRemoteDefaultBranch(repo_url);
	if (default_branch.empty() || !VGit::Checkout(repo, default_branch) || !VGit::Fetch(repo, "origin") ||
		!VGit::Pull(repo, default_branch, "pull_result.txt")) return false;
	VGitUtils::DoDeleteFile((std::filesystem::path(repo) / "pull_result.txt").string());

	// Clone the main/default branch
	// VGit::CloneRepositoryMain(repo_url);

	// If we want to use beta stuff
	if (beta) {
		LOG("Trying beta cloning...", HERE, "Ropeway");
		// If beta failed
		if (!VGitUtils::CloneBeta(merge_branches, repo, repo_url, blacklist)) {
			LOG("\n", HERE, "Ropeway");
			LOG("The repository couldn't be cloned successfully!", HERE, "Ropeway");
			LOG("\n", HERE, "Ropeway");

			// Save to file that it failed, so that we may exit early
			VGitUtils::SaveToFile("vgit_failed.txt", ":(");

			return false;
		}
	}

	return true;
}
