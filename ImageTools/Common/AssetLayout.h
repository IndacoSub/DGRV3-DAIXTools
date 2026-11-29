#pragma once

#include "Cloud.h"

#include <filesystem>
#include <string>

namespace ImageAssets {
	struct Layout {
		std::string graphics_repository;
		std::string download_repository;
		std::filesystem::path base_folder;
	};

	inline Layout SelectLayout(bool use_switch, bool use_xbox) {
		if (use_switch) return {Cloud::gfx_repo_name_switch, Cloud::dl_repo_name_switch, "base_ab"};
		return {Cloud::gfx_repo_name_pc, use_xbox ? Cloud::dl_repo_name_xbox : Cloud::dl_repo_name_pc, "base_spc"};
	}
}
