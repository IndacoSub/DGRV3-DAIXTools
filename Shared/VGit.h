// Team DAIX, 2026
// VGIT

// The majority of this code was written between 2020 and 2022

// Core Git command wrappers used by VGitUtils.

#pragma once

#include <string>
#include <iostream>
#include <cstdlib>
#include <filesystem>
#include "GitAuth.h"

// Alias 'fsys' to std::filesystem unless already defined elsewhere.
// Allows platform-specific overrides in other headers.

#ifndef fsys
#define fsys std::filesystem
#endif

#ifndef EncryptString
#define EncryptString(x) std::string{x}
#endif

#ifndef MAIN_BRANCH
#define MAIN_BRANCH EncryptString("master")
#endif
#ifndef MAIN_BRANCH_2
#define MAIN_BRANCH_2 EncryptString("main")
#endif

namespace VGit {
	namespace fs = std::filesystem;

	inline int Run(fs::path const& directory, std::vector<std::string> const& arguments, bool silent = false) {
#ifdef _DEBUG
		if (!silent) std::cout << "[DEBUG] Executing Git command." << std::endl;
#else
		(void)silent;
#endif
		DAIXProcess::Options options;
		options.working_directory = directory;
		return GitAuth::Run(arguments, std::move(options));
	}

	inline bool GetGitVersion() {
		std::cout << "\nObtaining Git version...\n" << std::endl;
		return Run({}, {"--version"}) == 0;
	}

	inline bool GetGitStatus() {
		return Run({}, {"status"}) == 0;
	}

	inline bool CloneRepositoryMain(std::string const& repository,
		fs::path const& directory = {}, fs::path const& destination = {}) {
		std::cout << "\nCloning the repository's default branch\n" << std::endl;
		std::vector<std::string> arguments{"clone", "--recursive", "--", repository};
		if (!destination.empty()) arguments.push_back(DAIXProcess::PathArgument(destination));
		return Run(directory, arguments) == 0;
	}

	inline bool CloneRepositoryBranch(std::string const& repository, std::string const& branch,
		fs::path const& directory = {}, fs::path const& destination = {}) {
		std::cout << "\nCloning branch: \"" << branch << "\"...\n" << std::endl;
		std::vector<std::string> arguments{"clone", "--recursive", "--branch", branch, "--", repository};
		if (!destination.empty()) arguments.push_back(DAIXProcess::PathArgument(destination));
		if (Run(directory, arguments) != 0) return false;
		std::cout << "\nRepository cloned!\n" << std::endl;
		return true;
	}

	inline bool Init(fs::path const& repo) {
		return Run(repo, {"init"}) == 0;
	}

	inline bool AddAll(fs::path const& repo) {
		return Run(repo, {"add", "."}) == 0;
	}

	inline bool AddEverything(fs::path const& repo) {
		return AddAll(repo);
	}

	inline int StagedStatus(fs::path const& repo) {
		return Run(repo, {"diff", "--cached", "--quiet"}, true);
	}

	inline bool Fetch(fs::path const& repo, std::string const& remote) {
		return Run(repo, {"fetch", "--", remote}) == 0;
	}

	inline bool RemoteAdd(fs::path const& repo, std::string const& repository) {
		return Run(repo, {"remote", "add", "--", "origin", repository}) == 0;
	}

	inline bool Checkout(fs::path const& repo, std::string const& branch) {
		return Run(repo, {"checkout", branch, "--"}) == 0;
	}

	inline bool Merge(fs::path const& repo, std::string const& branch, fs::path const& result_file) {
		DAIXProcess::Options options;
		options.working_directory = repo;
		options.output = result_file;
		options.merge_error = true;
		return GitAuth::Run({"merge", "--", "origin/" + branch}, std::move(options)) == 0;
	}

	inline bool Pull(fs::path const& repo, std::string const& branch, fs::path const& result_file) {
		DAIXProcess::Options options;
		options.working_directory = repo;
		options.output = result_file;
		options.merge_error = true;
		return GitAuth::Run({"pull", "--", "origin", branch}, std::move(options)) == 0;
	}

	inline bool Commit(fs::path const& repo, bool silent = false) {
		return Run(repo, {"commit"}, silent) == 0;
	}

	inline bool CommitWithMessage(fs::path const& repo, std::string const& message, bool silent = false) {
		return Run(repo, {"commit", "-m", message}, silent) == 0;
	}

	inline bool Push(fs::path const& repo, std::string const& remote, std::string const& branch) {
		return Run(repo, {"push", "--", remote, branch}) == 0;
	}

	inline bool Tag(fs::path const& repo, std::string const& version, std::string const& message) {
		return Run(repo, {"tag", "-a", "-m", message, "--", version}) == 0;
	}

	inline bool PushTag(fs::path const& repo, std::string const& tag) {
		return Push(repo, "origin", tag);
	}
}
