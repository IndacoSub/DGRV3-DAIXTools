// Team DAIX, 2026
// SHARED REPOSITORY CONFIGURATION
//
// This header centralizes repository owners, names, credentials, and download
// settings used by DailyManager, ImageTools, FontTools, and TextTools.

#pragma once

#include <string>

// Shared, source-controlled configuration for repository names and private
// GitHub access. GitHub account passwords are not accepted for HTTPS Git;
// github_token is a personal access token used by GitAuth.
namespace Cloud {
	inline const std::string github_username = "IndacoSub";
	inline const std::string github_token = "";

	// Owner and repository names for the project's source repositories.
	inline const std::string repo_owner = "IndacoSub";
	inline const std::string text_repo_name = "DGRV3";
	inline const std::string text_repo_en_name = "DGRV3_EN";
	inline const std::string gfx_repo_name_pc = "DGRV3-GFX";
	inline const std::string gfx_repo_name_switch = "DGRV3-AB-GFX";
	inline const std::string font_repo_name = "DGRV3-Font";
	inline const std::string daily_base_repo_name = "DGRV3";
	inline const std::string daily_tools_repo_name = "DGRV3-Tools";

	// DAILY has two historical repository-name sets. Both sets require private-repo credentials.
	inline const std::string daily_patches_repo_name = "DGRV3-Daily-Private";
	inline const std::string daily_text_repo_name = "DGRV3-Daily-Private-Text";
	inline const std::string daily_log_repo_name = "DGRV3-Daily-Private-Log";
	inline const std::string daily_spc_repo_name = "DGRV3-Daily-Private-SPC";
	inline const std::string daily_alt_patches_repo_name = "DGRV3-Daily";
	inline const std::string daily_alt_text_repo_name = "DGRV3-Daily-Text";
	inline const std::string daily_alt_log_repo_name = "DGRV3-Daily-Log";
	inline const std::string daily_alt_spc_repo_name = "DGRV3-Daily-SPC";

	// The base-file download repositories are separate from the GFX source repos.
	inline const std::string dl_repo_owner = "IndacoSub";
	inline const std::string dl_repo_username = "IndacoSub";
	inline const std::string dl_repo_token = "";
	inline const std::string dl_repo_name_pc = "";
	inline const std::string dl_repo_name_switch = "";
	inline const std::string dl_repo_name_xbox = "";
	inline std::string dl_branch{};
	inline std::string dl_repo_name{};

	inline std::string DownloadRepoOwner() {
		return dl_repo_owner.empty() ? repo_owner : dl_repo_owner;
	}
}
