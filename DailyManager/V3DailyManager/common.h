// Team DAIX, 2026
// V3DAILYMANAGER — SHARED TYPES AND CONFIGURATION
//
// This header defines the build-platform enum and V3DailyManager's shared
// runtime flags, repository settings, and selected build platforms. It also
// includes the shared logging, filesystem, and repository configuration.

#pragma once

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#define fsys std::filesystem
#define EncryptString(x) std::string{x}

#include "../../Shared/Common.h"
#include "../../Shared/Cloud.h"

//#define ALL_PLATFORMS
//#define YOLO

enum class Platform {
	None,
	PC,
	Switch,
	Xbox,
	PSVita,
	PS4,
	Android,
	iOS,
	Num,
};

inline bool use_private_daily_names = true;
inline bool all_platforms = false;
inline bool no_text = false;
inline bool no_gfx = false;
inline bool no_font = false;
inline bool no_cloud = false;
inline bool safe_mode = true;
inline bool has_gui = false;
inline std::string repo_owner = Cloud::repo_owner;
inline std::string base_repo_name = Cloud::daily_base_repo_name;
inline std::string specific_text_config = "";
inline std::string specific_gfx_config = "";
inline std::string specific_font_config = "";
inline std::vector<Platform> build_platforms{};
