// Team DAIX, 2026
#pragma once

#include "VGit.h"
#include "Files.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace VGitUtils {
	namespace fs = std::filesystem;

	inline std::string GetActualRepoURL(std::string const& repo_owner, std::string const& repo_name) {
		if (repo_owner.empty() || repo_name.empty()) return {};
		return "https://github.com/" + repo_owner + "/" + repo_name;
	}

	namespace Detail {
		inline constexpr std::string_view origin_prefix = "refs/remotes/origin/";

		inline void RemoveCarriageReturn(std::string& line) {
			if (!line.empty() && line.back() == '\r') line.pop_back();
		}
	}

	inline std::string GetDefaultBranch(fs::path const& repo) {
		DAIXProcess::Options options;
		options.working_directory = repo;
		auto const result = GitAuth::Capture({"symbolic-ref", "--quiet", "refs/remotes/origin/HEAD"}, options);
		if (result.status != 0) return {};

		std::istringstream output(result.output);
		std::string line;
		std::getline(output, line);
		Detail::RemoveCarriageReturn(line);
		if (line.compare(0, Detail::origin_prefix.size(), Detail::origin_prefix) != 0) return {};
		return line.substr(Detail::origin_prefix.size());
	}

	inline std::string GetRemoteDefaultBranch(std::string const& repo_url,
		GitAuth::Credentials const& credentials = GitAuth::GetCredentials()) {
		if (repo_url.empty()) return {};
		auto const result = GitAuth::Capture(credentials, {"ls-remote", "--symref", "--", repo_url, "HEAD"});
		if (result.status != 0) return {};

		std::istringstream output(result.output);
		constexpr std::string_view prefix = "ref: refs/heads/";
		std::string line;
		while (std::getline(output, line)) {
			Detail::RemoveCarriageReturn(line);
			if (line.compare(0, prefix.size(), prefix) != 0) continue;
			auto const separator = line.find('\t', prefix.size());
			if (separator == std::string::npos || separator == prefix.size() ||
				line.compare(separator + 1, std::string::npos, "HEAD") != 0) continue;
			return line.substr(prefix.size(), separator - prefix.size());
		}
		return {};
	}

	inline std::vector<std::string> CalculateBranches(fs::path const& repo, std::string* default_branch = nullptr) {
		DAIXProcess::Options options;
		options.working_directory = repo;
		if (default_branch) default_branch->clear();
		auto const result = GitAuth::Capture({"for-each-ref", "--sort=refname", "--format=%(refname)",
			"refs/remotes/origin/"}, options);
		if (result.status != 0) return {};

		std::vector<std::string> branches;
		std::istringstream output(result.output);
		std::string reference;
		while (std::getline(output, reference)) {
			Detail::RemoveCarriageReturn(reference);
			if (reference.compare(0, Detail::origin_prefix.size(), Detail::origin_prefix) != 0) continue;
			auto name = reference.substr(Detail::origin_prefix.size());
			if (!name.empty() && name != "HEAD") branches.push_back(std::move(name));
		}
		if (default_branch) *default_branch = GetDefaultBranch(repo);
		return branches;
	}

	inline bool RenameFolder(std::string const& old_name, std::string const& new_name) {
		std::error_code ec;
		std::filesystem::rename(old_name, new_name, ec);
		return !ec;
	}

	inline bool CopyFolder(std::filesystem::path const& source, std::filesystem::path const& destination) {
		std::error_code error;
		return DAIXFiles::CopyDirectory(source, destination, error);
	}

	inline bool DeleteFolder(std::filesystem::path const& folder_name) {
		std::error_code ec;
		std::filesystem::remove_all(folder_name, ec);
		return !ec;
	}

	inline bool DeleteDotGitFolder(void) {
		return DeleteFolder(".git");
	}

	inline bool DoDeleteFile(fs::path const& file_name) {
		std::error_code ec;
		std::filesystem::remove(file_name, ec);
		return !ec;
	}

	inline bool SaveToFile(fs::path const& file_name, std::string const& content) {
		std::ofstream output(file_name, std::ios::out | std::ios::app);
		if (!output) return false;
		output << content << std::endl;
		output.close();
		return static_cast<bool>(output);
	}

	inline bool DoMergeBranches(std::vector<std::string> const& beta_branches, fs::path const& repo,
		std::string const& beta_branch, std::string const& repo_url) {
		for (auto const& branch : beta_branches) {
			std::string const result_file = "merge_result.txt";
			std::cout << "Merging branch \"" << branch << "\"..." << std::endl;
			bool const merge_succeeded = VGit::Merge(repo, branch, result_file);
			std::ifstream output(repo / result_file);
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
			if (!DoDeleteFile(repo / result_file)) return false;

			if (found_conflicts) {
				std::cout << "Merge conflict; retrying with beta branch \"" << beta_branch << "\"." << std::endl;
				if (!DeleteFolder(repo)) return false;
				return VGit::CloneRepositoryBranch(repo_url, beta_branch, {}, repo) && fs::is_directory(repo);
			}
			if (!merge_succeeded || !VGit::AddAll(repo)) return false;

			int const staged_status = VGit::StagedStatus(repo);
			if (staged_status == 1) {
				if (!VGit::CommitWithMessage(repo, branch, true)) return false;
			}
			else if (staged_status != 0) {
				return false;
			}
		}
		return true;
	}

	inline bool CloneBeta(bool merge_branches, fs::path const& repo, std::string const& repo_url,
		std::vector<std::string> const& blacklist = {}) {
		if (!fs::is_directory(repo)) return false;

		std::string default_branch;
		auto const branches = CalculateBranches(repo, &default_branch);
		if (branches.empty()) return false;
		if (default_branch.empty()) default_branch = GetRemoteDefaultBranch(repo_url);
		if (default_branch.empty()) return false;

		std::cout << "Default branch: " << default_branch << std::endl;
		std::vector<std::string> beta_branches;
		for (auto const& branch : branches) {
			if (branch == default_branch || branch == "main" || branch == "master") continue;
			if (std::find(blacklist.begin(), blacklist.end(), branch) != blacklist.end()) continue;
			beta_branches.push_back(branch);
		}

		if (beta_branches.empty()) return true;
		for (auto const& branch : beta_branches) std::cout << "Beta branch found: " << branch << std::endl;
		if (merge_branches) return DoMergeBranches(beta_branches, repo, beta_branches.front(), repo_url);
		if (!DeleteFolder(repo)) return false;
		return VGit::CloneRepositoryBranch(repo_url, beta_branches.front(), {}, repo) && fs::is_directory(repo);
	}

	enum class CloneResult { Success, GitUnavailable, CheckoutFailed, BetaFailed };

	inline CloneResult CloneRepository(fs::path const& directory, std::string const& name, std::string const& url,
		bool beta, std::vector<std::string> const& blacklist) {
		if (!VGit::GetGitVersion()) return CloneResult::GitUnavailable;
		auto const checkout = directory / name;
		if (!VGit::CloneRepositoryMain(url, directory, name) || !fs::is_directory(checkout)) {
			return CloneResult::CheckoutFailed;
		}
		if (beta && !CloneBeta(true, checkout, url, blacklist)) return CloneResult::BetaFailed;
		return fs::is_directory(checkout) ? CloneResult::Success : CloneResult::CheckoutFailed;
	}
}
