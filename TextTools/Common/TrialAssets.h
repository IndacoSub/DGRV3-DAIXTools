#pragma once

#include <array>
#include <string_view>

namespace TextTrial {
	inline constexpr std::array<std::string_view, 20> stems{
		"hanron_01", "hanron_02", "hanron_03", "hanron_04", "hanron_05", "hanron_06",
		"kokoronpa_08", "nico_06",
		"nonstop_01", "nonstop_02", "nonstop_03", "nonstop_04", "nonstop_05", "nonstop_06",
		"panic_01", "panic_02", "panic_03", "panic_04", "panic_05", "panic_06"
	};

	inline bool IsTrialAsset(std::string_view path) {
		if (path.find(".spc") == std::string_view::npos && path.find(".SPC") == std::string_view::npos) return false;
		for (auto const* pattern : {"hanron_", "kokoronpa_08_", "nico_06_", "nonstop_", "panic_"}) {
			if (path.find(pattern) != std::string_view::npos) return true;
		}
		return false;
	}
}
