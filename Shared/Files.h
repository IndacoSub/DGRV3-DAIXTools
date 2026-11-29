#pragma once

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#endif

namespace DAIXFiles {
	namespace fs = std::filesystem;

	class TemporaryDirectory {
	public:
		TemporaryDirectory(fs::path const& parent, std::error_code& error) {
			error.clear();
			auto const directory = parent.empty() ? fs::current_path(error) : fs::absolute(parent, error);
			if (error) return;
#ifdef _WIN32
			static std::atomic<unsigned long long> sequence{0};
			for (int attempt = 0; attempt < 16; ++attempt) {
				auto const stamp = std::chrono::steady_clock::now().time_since_epoch().count();
				auto candidate = directory / (".daix-" + std::to_string(GetCurrentProcessId()) + "-" +
					std::to_string(stamp) + "-" + std::to_string(sequence.fetch_add(1)));
				if (fs::create_directory(candidate, error)) {
					path_ = std::move(candidate);
					return;
				}
				if (error && error != std::errc::file_exists) return;
			}
			error = std::make_error_code(std::errc::file_exists);
#else
			std::string candidate = (directory / ".daix-XXXXXX").string();
			if (::mkdtemp(candidate.data())) {
				path_ = std::move(candidate);
			}
			else {
				error = std::error_code(errno, std::generic_category());
			}
#endif
		}

		TemporaryDirectory(TemporaryDirectory const&) = delete;
		TemporaryDirectory& operator=(TemporaryDirectory const&) = delete;

		~TemporaryDirectory() {
			if (!path_.empty()) {
				std::error_code ignored;
				fs::remove_all(path_, ignored);
			}
		}

		fs::path const& path() const noexcept { return path_; }
		fs::path Release() noexcept { return std::exchange(path_, {}); }

	private:
		fs::path path_;
	};

	inline fs::path RelativePath(fs::path const& root, fs::path const& file) {
		auto const relative = file.lexically_normal().lexically_relative(root.lexically_normal());
		if (relative.empty() || relative.has_root_path() || *relative.begin() == "..") return {};
		return relative;
	}

	inline bool ReplaceFile(fs::path const& source, fs::path const& destination, std::error_code& error) noexcept {
#ifdef _WIN32
		if (MoveFileExW(source.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
			error.clear();
		}
		else {
			error = std::error_code(static_cast<int>(GetLastError()), std::system_category());
		}
#else
		fs::rename(source, destination, error);
#endif
		return !error;
	}

	inline bool CopyDirectory(fs::path const& source, fs::path const& destination, std::error_code& error) {
		if (!fs::is_directory(source, error)) {
			if (!error) error = std::make_error_code(std::errc::not_a_directory);
			return false;
		}
		fs::create_directories(destination, error);
		if (error) return false;

		fs::copy(source, destination, fs::copy_options::recursive | fs::copy_options::overwrite_existing, error);
		return !error;
	}

	inline std::vector<fs::path> FindEmptyFiles(fs::path const& directory, std::error_code& error) {
		std::vector<fs::path> files;
		for (auto entry = fs::recursive_directory_iterator(directory, error);
			!error && entry != fs::recursive_directory_iterator{}; entry.increment(error)) {
			auto const status = entry->symlink_status(error);
			if (error) break;
			if (!fs::is_regular_file(status)) continue;
			auto const size = entry->file_size(error);
			if (error) break;
			if (size == 0) files.push_back(entry->path());
		}
		return files;
	}
}
