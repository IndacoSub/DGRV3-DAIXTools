// Team DAIX, 2026
// VGIT

// The majority of this code was written between 2020 and 2022

// Core Git command wrappers and system utilities used by VGitUtils.
// Provides thin abstractions over shell-based Git operations.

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

// Predefined Git command strings used to build shell commands.
// These are concatenated with repository paths, branch names, or arguments.

#define GIT_COMMAND_ADD std::string{EncryptString("git add ")}
#define GIT_COMMAND_CHECKOUT std::string{EncryptString("git checkout ")}
#define GIT_COMMAND_CLONE std::string{EncryptString("git clone --recursive ")}
#define GIT_COMMAND_COMMIT std::string{EncryptString("git commit ")}
#define GIT_COMMAND_FETCH std::string{EncryptString("git fetch ")}
#define GIT_COMMAND_INIT std::string{EncryptString("git init")}
#define GIT_COMMAND_LIST_BRANCHES std::string{EncryptString("git branch -r")}
#define GIT_COMMAND_MERGE std::string{EncryptString("git merge ")}
#define GIT_COMMAND_PULL std::string{EncryptString("git pull ")}
#define GIT_COMMAND_PUSH std::string{EncryptString("git push ")}
#define GIT_COMMAND_PUSH_TAG std::string{EncryptString("git push origin ")}
#define GIT_COMMAND_REMOTE_ADD std::string{EncryptString("git remote add origin ")}
#define GIT_COMMAND_STATUS std::string{EncryptString("git status")}
#define GIT_COMMAND_TAG std::string{EncryptString("git tag -a ")}
#define GIT_COMMAND_VER std::string{EncryptString("git --version")}

namespace System {
	inline int Execute(std::string const& command, bool const& silent = false);
	inline int ExecuteCD(std::string const& repo, std::string const& command, bool const& silent = false);
}


namespace System {

	// Executes a shell command directly. If 'silent' is true, suppresses echo.
	// Used for commands that do not require changing directories.

	inline int Execute(std::string const& command, bool const& silent) {
#ifdef _DEBUG
		if (!silent) std::cout << "[DEBUG] Executing Git command." << std::endl;
#endif
		return GitAuth::Run(command);
	}

	// Executes a shell command after switching to the specified repository folder.
	// Useful for Git commands that must run inside the repo directory.


	inline int ExecuteCD(std::string const& repo, std::string const& command, bool const& silent) {
#ifdef _WIN32
		std::string const c = "cd /d \"" + repo + "\" && " + command;
#else
		std::string const c = "cd \"" + repo + "\" && " + command;
#endif

#ifdef _DEBUG
		if (!silent) std::cout << "[DEBUG] Executing Git command in " << repo << std::endl;
#endif
		return GitAuth::Run(c);
	}
}

namespace VGit {
	inline bool AddAll(std::string const& repo);
	inline bool AddEverything(std::string const& repo);
	inline bool Checkout(std::string const& repo, std::string const& branch);
	inline bool CloneRepositoryBranch(std::string const& repository, std::string const& branch_name);
	inline bool CloneRepositoryMain(std::string const& repository);
	inline bool Commit(std::string const& repo, bool const& silent = false);
	inline bool CommitWithMessage(std::string const& repo, std::string const& message, bool const& silent = false);
	inline bool Fetch(std::string const& repo, std::string const& branch);
	inline bool GetGitStatus(void);
	inline bool GetGitVersion(void);
	inline bool Init(std::string const& repo);
	inline bool Merge(std::string const& repo, std::string const& branch, std::string const& result_file);
	inline bool Pull(std::string const& repo, std::string const& branch, std::string const& result_file);
	inline bool Push(std::string const& repo, std::string const& remote, std::string const& branch);
	inline bool PushTag(std::string const& repo, std::string const& tag_name);
	inline bool RemoteAdd(std::string const& repository);
	inline bool Tag(std::string const& repo, std::string const& version, std::string const& message);
}

namespace VGit {
	inline bool GetGitVersion(void) {
		std::cout << std::endl;
		std::cout << "Obtaining Git version..." << std::endl;
		std::cout << std::endl;

		return System::Execute(GIT_COMMAND_VER) == 0;
	}

	inline bool GetGitStatus(void) {

		return System::Execute(GIT_COMMAND_STATUS) == 0;
	}

	// Clones the repository's default branch (master/main) using --recursive.

	inline bool CloneRepositoryMain(std::string const& repository) {

		std::cout << std::endl;
		std::cout << "Cloning the repository's default branch" << std::endl;
		std::cout << std::endl;

		std::string const command = GIT_COMMAND_CLONE + "\"" + repository + "\"";
		return System::Execute(command) == 0;
	}

	// Clones a specific branch using 'git clone -b'. Includes submodules.

	inline bool CloneRepositoryBranch(std::string const& repository, std::string const& branch_name) {

		std::cout << std::endl;
		std::cout << "Cloning branch: \"" << branch_name << "\"..." << std::endl;
		std::cout << std::endl;

		std::string const command = "git clone --recursive --branch \"" + branch_name + "\" \"" + repository + "\"";
		if (System::Execute(command) != 0) return false;

		std::cout << std::endl;
		std::cout << "Repository cloned!" << std::endl;
		std::cout << std::endl;
		return true;
	}

	inline bool Init(std::string const& repo) {
		return System::ExecuteCD(repo, GIT_COMMAND_INIT) == 0;
	}

	// Stages all changes in the repository (equivalent to 'git add .').


	inline bool AddEverything(std::string const& repo) {

		std::string const& command = GIT_COMMAND_ADD + ".";

		return System::ExecuteCD(repo, command) == 0;
	}

	inline bool Fetch(std::string const& repo, std::string const& branch) {

		std::string const command = GIT_COMMAND_FETCH + branch;

		return System::ExecuteCD(repo, command) == 0;
	}

	inline bool RemoteAdd(std::string const& repository) {

		std::string const command = GIT_COMMAND_REMOTE_ADD + repository;

		return System::ExecuteCD(repository, command) == 0;
	}

	inline bool Checkout(std::string const& repo, std::string const& branch) {

		std::string const command = GIT_COMMAND_CHECKOUT + branch;

		return System::ExecuteCD(repo, command) == 0;
	}

	// Merges a remote branch into the current branch.
	// Redirects output to a file so merge conflicts can be detected later.


	inline bool Merge(std::string const& repo, std::string const& branch, std::string const& result_file) {

		std::string const command = GIT_COMMAND_MERGE + "\"origin/" + branch + "\" > \"" + result_file + "\" 2>&1";

		return System::ExecuteCD(repo, command) == 0;
	}

	// Pulls updates from a remote branch and logs the output to a file.


	inline bool Pull(std::string const& repo, std::string const& branch, std::string const& result_file) {

		std::string const command = GIT_COMMAND_PULL + "origin \"" + branch + "\" > \"" + result_file + "\" 2>&1";

		return System::ExecuteCD(repo, command) == 0;
	}

	inline bool Commit(std::string const& repo, bool const& silent) {
		return System::ExecuteCD(repo, GIT_COMMAND_COMMIT, silent) == 0;
	}

	// Creates a commit with a custom message. Supports silent execution.


	inline bool CommitWithMessage(std::string const& repo, std::string const& message, bool const& silent) {
		return System::ExecuteCD(repo, GIT_COMMAND_COMMIT + "-m \"" + message + "\"", silent) == 0;
	}

	inline bool Push(std::string const& repo, std::string const& remote, std::string const& branch) {
		return System::ExecuteCD(repo, GIT_COMMAND_PUSH + remote + " " + branch) == 0;
	}

	inline bool AddAll(std::string const& repo) {
		return System::ExecuteCD(repo, GIT_COMMAND_ADD + ".") == 0;
	}

	// Creates an annotated tag with a message.


	inline bool Tag(std::string const& repo, std::string const& version, std::string const& message) {
		return System::ExecuteCD(repo, GIT_COMMAND_TAG + version + " -m \"" + message + "\"") == 0;
	}

	// Pushes a tag to the remote repository (origin).


	inline bool PushTag(std::string const& repo, std::string const& tag_name) {
		return System::ExecuteCD(repo, GIT_COMMAND_PUSH_TAG + tag_name) == 0;
	}
}
