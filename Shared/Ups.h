#pragma once

#include "Process.h"
#include "Strings.h"

#include <initializer_list>

namespace DAIXUps {
	namespace fs = std::filesystem;

	inline std::string CreateDiff(fs::path const& tool, fs::path const& base, fs::path const& modified,
		fs::path const& output) {
		if (!fs::is_regular_file(base)) return "UPS base file missing: " + base.string();
		if (!fs::is_regular_file(modified)) return "UPS modified file missing: " + modified.string();
		if (output.filename().empty()) return "UPS output filename is missing.";

		std::error_code error;
		if (!output.parent_path().empty()) {
			fs::create_directories(output.parent_path(), error);
			if (error) return "Could not prepare UPS output directory: " + error.message();
		}
		DAIXFiles::TemporaryDirectory staging(output.parent_path(), error);
		if (error) return "Could not prepare temporary UPS output: " + error.message();

		auto const temporary = staging.path() / output.filename();
		int const status = DAIXProcess::RunProgram(tool,
			{"diff", "--base", DAIXProcess::PathArgument(base), "--modified", DAIXProcess::PathArgument(modified),
			"--output", DAIXProcess::PathArgument(temporary)});
		if (status != 0) return "UPS tool exited with status " + std::to_string(status) + " for " + modified.string();
		if (!fs::is_regular_file(temporary, error) || fs::file_size(temporary, error) == 0 || error) {
			return "UPS tool produced no patch for " + modified.string();
		}
		if (!DAIXFiles::ReplaceFile(temporary, output, error)) {
			return "Could not replace UPS patch " + output.string() + ": " + error.message();
		}
		return {};
	}

	// ImageTools and FontTools use matching relative paths for originals and modified assets.
	inline std::string PatchTree(fs::path const& tool, fs::path const& base_dir, fs::path const& modified_dir,
		fs::path const& output_dir, std::initializer_list<std::string_view> extensions, bool require_base) {
		if (!fs::is_regular_file(tool)) return "UPS patcher not found in " + tool.string();
		if (!fs::is_directory(base_dir)) return "UPS base directory not found: " + base_dir.string();
		if (!fs::is_directory(modified_dir)) return "UPS input directory not found: " + modified_dir.string();
		fs::create_directories(output_dir);

		for (auto const& entry : fs::recursive_directory_iterator(modified_dir)) {
			if (!entry.is_regular_file()) continue;
			auto const extension = DAIXStrings::LowerAscii(entry.path().extension().string());
			if (std::find(extensions.begin(), extensions.end(), extension) == extensions.end()) continue;

			auto const relative = DAIXFiles::RelativePath(modified_dir, entry.path());
			if (relative.empty()) return "UPS input is outside the modified directory: " + entry.path().string();
			if (std::find(relative.begin(), relative.end(), fs::path("base_spc")) != relative.end() ||
				std::find(relative.begin(), relative.end(), fs::path("base_ab")) != relative.end()) continue;
			auto const stem = entry.path().stem().native();
			auto const suffix = fs::path("_normal").native();
			if (stem.size() >= suffix.size() && stem.compare(stem.size() - suffix.size(), suffix.size(), suffix) == 0) continue;

			auto const base = base_dir / relative;
			if (!require_base && !fs::exists(base)) continue;
			auto output = output_dir / relative.parent_path() / relative.stem();
			output += "_patch.ups";
			auto const failure = CreateDiff(tool, base, entry.path(), output);
			if (!failure.empty()) return failure;
		}

		std::vector<fs::path> unused_files;
		for (auto const& entry : fs::recursive_directory_iterator(output_dir)) {
			if (!entry.is_directory() && DAIXStrings::LowerAscii(entry.path().extension().string()) != ".ups") {
				unused_files.push_back(entry.path());
			}
		}
		for (auto const& unused : unused_files) fs::remove(unused);
		return {};
	}
}
