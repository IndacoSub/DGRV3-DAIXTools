#pragma once

#include "AssetLayout.h"
#include "../../Shared/Files.h"
#include "../../Shared/VGitUtils.h"

#include <optional>
#include <string_view>
#include <vector>

namespace ImageAssets {
	namespace fs = std::filesystem;

	struct DownloadSource {
		std::string owner;
		std::string repository;
		std::string branch;
		GitAuth::Credentials credentials;
	};

	inline std::optional<DownloadSource> ResolveDownloadSource(std::string const& repository, std::string& error) {
		DownloadSource source{Cloud::DownloadRepoOwner(), repository, {}, {
			Cloud::dl_repo_username.empty() ? Cloud::github_username : Cloud::dl_repo_username,
			Cloud::dl_repo_token.empty() ? Cloud::github_token : Cloud::dl_repo_token}};
		if (source.owner.empty() || source.repository.empty() ||
			source.credentials.username.empty() || source.credentials.token.empty()) {
			error = "Configure the private base-file repository and credentials in Shared/Cloud.h.";
			return std::nullopt;
		}
		auto const url = VGitUtils::GetActualRepoURL(source.owner, source.repository);
		source.branch = VGitUtils::GetRemoteDefaultBranch(url, source.credentials);
		if (source.branch.empty()) {
			error = "Could not determine the base-file repository's default branch.";
			return std::nullopt;
		}
		error.clear();
		return source;
	}

	inline std::string EncodeUrlPath(std::string_view path) {
		constexpr std::string_view hex = "0123456789ABCDEF";
		std::string result;
		for (unsigned char byte : path) {
			if ((byte >= 'A' && byte <= 'Z') || (byte >= 'a' && byte <= 'z') ||
				(byte >= '0' && byte <= '9') || byte == '_' || byte == '-' || byte == '.' || byte == '~' || byte == '/') {
				result += static_cast<char>(byte);
			}
			else {
				result += '%';
				result += hex[byte >> 4];
				result += hex[byte & 15];
			}
		}
		return result;
	}

	inline bool Fetch(GitAuth::Credentials const& credentials, std::string const& url, fs::path const& file) {
		if (GitAuth::RunCurl(credentials, {"--fail", "--silent", "--show-error", "--location", "--retry", "3",
			"--retry-delay", "1", "--output", DAIXProcess::PathArgument(file), url}) != 0) return false;
		std::error_code error;
		return fs::is_regular_file(file, error) && fs::file_size(file, error) > 0 && !error;
	}

	inline bool DownloadArchive(DownloadSource const& source, fs::path const& destination) {
		std::error_code error;
		DAIXFiles::TemporaryDirectory temporary(destination.parent_path(), error);
		if (error) return false;
		auto const archive = temporary.path() / "download.zip";
		auto const url = "https://github.com/" + source.owner + "/" + source.repository +
			"/archive/refs/heads/" + EncodeUrlPath(source.branch) + ".zip";
		return Fetch(source.credentials, url, archive) && DAIXFiles::ReplaceFile(archive, destination, error);
	}

	inline bool DownloadAsset(DownloadSource const& source, fs::path const& root, fs::path const& destination,
		std::vector<fs::path> const& candidates) {
		auto const relative = DAIXFiles::RelativePath(root, destination);
		if (relative.empty() || relative == ".") return false;

		std::error_code error;
		fs::create_directories(destination.parent_path(), error);
		if (error) return false;
		DAIXFiles::TemporaryDirectory temporary(destination.parent_path(), error);
		if (error) return false;
		auto const url = "https://raw.githubusercontent.com/" + source.owner + "/" + source.repository +
			"/" + EncodeUrlPath(source.branch) + "/";
		auto const downloaded = temporary.path() / "download";
		for (auto const& candidate : candidates) {
			auto const bytes = candidate.generic_u8string();
			auto const encoded = EncodeUrlPath({reinterpret_cast<char const*>(bytes.data()), bytes.size()});
			fs::remove(downloaded, error);
			if (error) return false;
			if (!Fetch(source.credentials, url + encoded, downloaded)) continue;

			auto const backup = root.parent_path() / "danganronpa_files_copy" / relative;
			fs::create_directories(backup.parent_path(), error);
			if (error) return false;
			DAIXFiles::TemporaryDirectory backup_directory(backup.parent_path(), error);
			if (error) return false;
			auto const staged_backup = backup_directory.path() / "backup";
			if (!fs::copy_file(downloaded, staged_backup, error) ||
				!DAIXFiles::ReplaceFile(staged_backup, backup, error)) return false;
			return DAIXFiles::ReplaceFile(downloaded, destination, error);
		}
		return false;
	}
}
