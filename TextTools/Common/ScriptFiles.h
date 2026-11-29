#pragma once

#include "../../Shared/Files.h"

#include <algorithm>
#include <array>
#include <string_view>

namespace TextScripts {
	// These indexes are serialized by Necronomicon and correspond to Electrohammer's SPC table.
	inline constexpr std::array<std::string_view, 14> folders{
		"test", "subroutine", "prologue", "MapObjName", "game_resident", "gallery", "epilogue",
		"chapter6", "chapter5", "chapter4", "chapter3", "chapter2", "chapter1", "ainori"
	};

	inline bool IsDataPath(std::string_view path) {
		constexpr std::array<std::string_view, 6> excluded{"_sha", "_lines", "README", "LICENSE", ".git", "Baked"};
		return std::none_of(excluded.begin(), excluded.end(), [path](std::string_view marker) {
			return path.find(marker) != std::string_view::npos;
		});
	}

	inline std::filesystem::path CorrespondingFile(std::filesystem::path const& file,
		std::filesystem::path const& source_root, std::filesystem::path const& target_root) {
		auto const relative = DAIXFiles::RelativePath(source_root, file);
		if (relative.empty() || relative == ".") return {};
		return target_root / relative;
	}
}
