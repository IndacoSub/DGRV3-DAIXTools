#pragma once

// Team DAIX, 2026
// V3DAILYMANAGER — REMOTE REPOSITORY INTERFACE
//
// This header declares repository cloning, publication, and the README and
// .gitignore updates performed before DAILY uploads its generated files.

#include <filesystem>
#include <vector>
#include <string>
#include "common.h"

namespace Remote {
	bool Clone(std::string const& repo, std::string const& repo_url, fsys::path const& current_dir,
		bool const& beta, std::vector<std::string> const& taken_branches);

	bool UploadToCloud(fsys::path const& current_dir, std::string const& upload_repo, std::string const& info,
		std::string const& repo_owner, std::string const& patches_repo, std::string const& text_repo, std::string const& log_repo);
	bool UpdateGitignore(fsys::path const& file_location, bool const& allow_txt, bool const& allow_patches, bool const& allow_spc);
	bool UpdateReadme(fsys::path const& readme_location, fsys::path const& current_dir, std::string const& time,
		std::string const& repo_owner, std::string const& patches_repo, std::string const& text_repo, std::string const& log_repo);
	bool UpdateReadmeEN(std::vector<std::string> const& percentages, fsys::path const& readme_file_en, std::string const& time,
		std::string const& repo_owner, std::string const& patches_repo, std::string const& text_repo, std::string const& log_repo);
	bool UpdateReadmeIT(std::vector<std::string> const& percentages, fsys::path const& readme_file_it, std::string const& time,
		std::string const& repo_owner, std::string const& patches_repo, std::string const& text_repo, std::string const& log_repo);
}
