// Team DAIX, 2026
// SHARED REPOSITORY AND FILE UTILITIES
//
// This header provides reusable Git branch discovery, cloning/merging, folder
// copying and renaming, and file-save/delete operations used by all toolsets.

#pragma once

#include "VGit.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace VGitUtils {
	inline bool CloneBeta(bool merge_branches, std::string const& repo, std::string const& repo_url,
		std::vector<std::string> const& blacklist = {});
	inline std::string GetActualRepoURL(std::string const& repo_owner, std::string const& repo_name);
	inline std::vector<std::string> CalculateBranches(std::string const& repo, std::string* default_branch = nullptr);
	inline std::string GetDefaultBranch(std::string const& repo);
	inline std::string GetRemoteDefaultBranch(std::string const& repo_url);
	inline bool CopyFolder(std::string const& old_name, std::string const& new_name);
	inline bool DeleteDotGitFolder(void);
	inline bool DeleteFolder(std::string const& folder_name);
	inline bool DoDeleteFile(std::string const& file_name);
	inline bool DoMergeBranches(std::vector<std::string> const& beta_branches, std::string const& repo,
		std::string const& beta_branch, std::string const& repo_url);
	inline bool ListBranches(std::string const& repo, bool save_results, std::string const& filename = "");
	inline bool RenameFolder(std::string const& old_name, std::string const& new_name);
	inline bool SaveToFile(std::string const& file_name, std::string const& content);
}

namespace VGitUtils {
	inline bool ListBranches(std::string const& repo, bool save_results, std::string const& filename) {
		std::string command = GIT_COMMAND_LIST_BRANCHES;
		if (save_results) command += " > \"" + filename + "\" 2>&1";
		return System::ExecuteCD(repo, command) == 0;
	}

	inline std::string GetActualRepoURL(std::string const& repo_owner, std::string const& repo_name) {
		if (repo_owner.empty() || repo_name.empty()) return {};
		return "https://github.com/" + repo_owner + "/" + repo_name;
	}

	inline std::string GetDefaultBranch(std::string const& repo) {
		std::ifstream head(std::filesystem::path(repo) / ".git" / "refs" / "remotes" / "origin" / "HEAD");
		std::string line;
		if (!std::getline(head, line)) return {};
		constexpr char const* prefix = "ref: refs/remotes/origin/";
		std::string const expected_prefix(prefix);
		if (line.rfind(expected_prefix, 0) != 0) return {};
		return line.substr(expected_prefix.size());
	}

	inline std::string GetRemoteDefaultBranch(std::string const& repo_url) {
		if (repo_url.empty()) return {};
		static std::atomic<unsigned long long> sequence{ 0 };
		std::error_code ec;
		std::filesystem::path const temp_dir = std::filesystem::temp_directory_path(ec);
		if (ec) return {};
		auto const stamp = std::chrono::steady_clock::now().time_since_epoch().count();
		std::filesystem::path const output_path = temp_dir /
			("daix-vgit-head-" + std::to_string(stamp) + "-" + std::to_string(sequence.fetch_add(1)) + ".txt");
		std::string const command = "git ls-remote --symref \"" + repo_url + "\" HEAD > \"" + output_path.string() + "\" 2>&1";
		int const status = System::Execute(command);
		std::ifstream output(output_path);
		std::string line;
		std::string branch;
		if (status == 0) {
			std::string const prefix = "ref: refs/heads/";
			while (std::getline(output, line)) {
				if (line.rfind(prefix, 0) != 0) continue;
				auto const separator = line.find('\t', prefix.size());
				if (separator == std::string::npos || separator == prefix.size() ||
					line.compare(separator + 1, std::string::npos, "HEAD") != 0) continue;
				branch = line.substr(prefix.size(), separator - prefix.size());
				break;
			}
		}
		output.close();
		std::filesystem::remove(output_path, ec);
		return branch;
	}

	inline bool RenameFolder(std::string const& old_name, std::string const& new_name) {
		std::error_code ec;
		std::filesystem::rename(old_name, new_name, ec);
		return !ec;
	}

	inline bool CopyFolder(std::string const& old_name, std::string const& new_name) {
		std::error_code ec;
		if (!std::filesystem::is_directory(old_name, ec) || ec) return false;
		std::filesystem::create_directories(new_name, ec);
		if (ec) return false;
		std::filesystem::copy(old_name, new_name,
			std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);
		return !ec;
	}

	inline std::vector<std::string> CalculateBranches(std::string const& repo, std::string* default_branch) {
		std::vector<std::string> branches;
		if (default_branch) default_branch->clear();
		std::ifstream input(std::filesystem::path(repo) / "branches.txt");
		std::string line;
		while (std::getline(input, line)) {
			auto const first = line.find_first_not_of(" \t\r\n");
			if (first == std::string::npos) continue;
			auto const last = line.find_last_not_of(" \t\r\n");
			line = line.substr(first, last - first + 1);

			auto const arrow = line.find(" -> ");
			if (arrow != std::string::npos) {
				std::string const left = line.substr(0, arrow);
				std::string const right = line.substr(arrow + 4);
				constexpr char const* head_name = "origin/HEAD";
				constexpr char const* origin_prefix = "origin/";
				if (left == head_name && right.rfind(origin_prefix, 0) == 0 && default_branch) {
					*default_branch = right.substr(std::string(origin_prefix).size());
				}
				continue;
			}

			constexpr char const* origin_prefix = "origin/";
			if (line.rfind(origin_prefix, 0) != 0) continue;
			std::string branch = line.substr(std::string(origin_prefix).size());
			if (!branch.empty() && branch != "HEAD") branches.push_back(std::move(branch));
		}
		return branches;
	}

	inline std::vector<std::string> CalculateBranches(std::string const& repo) {
		return CalculateBranches(repo, nullptr);
	}

	inline bool DeleteFolder(std::string const& folder_name) {
		std::error_code ec;
		std::filesystem::remove_all(folder_name, ec);
		return !ec;
	}

	inline bool DeleteDotGitFolder(void) {
		return DeleteFolder(".git");
	}

	inline bool DoDeleteFile(std::string const& file_name) {
		std::error_code ec;
		std::filesystem::remove(file_name, ec);
		return !ec;
	}

	inline bool SaveToFile(std::string const& file_name, std::string const& content) {
		std::ofstream output(file_name, std::ios::out | std::ios::app);
		if (!output) return false;
		output << content << std::endl;
		output.close();
		return static_cast<bool>(output);
	}

	inline bool DoMergeBranches(std::vector<std::string> const& beta_branches, std::string const& repo,
		std::string const& beta_branch, std::string const& repo_url) {
		for (auto const& branch : beta_branches) {
			std::string const result_file = "merge_result.txt";
			std::cout << "Merging branch \"" << branch << "\"..." << std::endl;
			bool const merge_succeeded = VGit::Merge(repo, branch, result_file);
			std::ifstream output(std::filesystem::path(repo) / result_file);
			std::string line;
			bool found_conflicts = false;
			while (std::getline(output, line)) {
				if (line.find("CONFLICT") != std::string::npos) {
					found_conflicts = true;
					if (!SaveToFile("conflicts.txt", "Merging branch \"" + branch + "\": " + line)) return false;
					break;
				}
			}
			output.close();
			if (!DoDeleteFile((std::filesystem::path(repo) / result_file).string())) return false;

			if (found_conflicts) {
				std::cout << "Merge conflict; retrying with beta branch \"" << beta_branch << "\"." << std::endl;
				if (!DeleteFolder(repo)) return false;
				return VGit::CloneRepositoryBranch(repo_url, beta_branch) && std::filesystem::is_directory(repo);
			}
			if (!merge_succeeded) return false;
			if (!VGit::AddEverything(repo)) return false;

			int const staged_status = System::ExecuteCD(repo, "git diff --cached --quiet", true);
			if (staged_status == 1) {
				if (!VGit::CommitWithMessage(repo, branch, true)) return false;
			}
			else if (staged_status != 0) {
				return false;
			}
		}
		return true;
	}

	inline bool CloneBeta(bool merge_branches, std::string const& repo, std::string const& repo_url,
		std::vector<std::string> const& blacklist) {
		if (!std::filesystem::is_directory(repo)) return false;
		if (!ListBranches(repo, true, "branches.txt")) return false;

		std::string default_branch;
		std::vector<std::string> const branches = CalculateBranches(repo, &default_branch);
		if (default_branch.empty()) default_branch = GetDefaultBranch(repo);
		if (default_branch.empty()) default_branch = GetRemoteDefaultBranch(repo_url);
		DoDeleteFile((std::filesystem::path(repo) / "branches.txt").string());
		if (default_branch.empty() || branches.empty()) return false;

		std::cout << "Default branch: " << default_branch << std::endl;
		std::vector<std::string> beta_branches;
		for (auto const& branch : branches) {
			if (branch == default_branch || branch == "main" || branch == "master") continue;
			if (std::find(blacklist.begin(), blacklist.end(), branch) != blacklist.end()) continue;
			beta_branches.push_back(branch);
		}

		if (beta_branches.empty()) return true;
		for (auto const& branch : beta_branches) std::cout << "Beta branch found: " << branch << std::endl;
		if (!merge_branches) {
			if (!DeleteFolder(repo)) return false;
			return VGit::CloneRepositoryBranch(repo_url, beta_branches.front()) && std::filesystem::is_directory(repo);
		}
		return DoMergeBranches(beta_branches, repo, beta_branches.front(), repo_url);
	}
}
