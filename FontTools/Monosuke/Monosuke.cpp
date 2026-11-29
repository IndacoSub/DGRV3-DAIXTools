// Team DAIX, 2026
// MONOSUKE — FONTTOOLS UPS PATCH GENERATOR

// The majority of this code was written between 2020 and 2022

// Pair modified font SPCs from Monokid with the originals at matching paths
// under base_fonts_copy and write their patches into Distribute-Font.

#include "../Common/Common.h"
#include "../../Shared/Ups.h"

int main() {
	auto const current_dir = std::filesystem::current_path();
	auto const bases = current_dir / Cloud::font_repo_name / "base_spc";
	auto const ups = bases / DAIXProcess::ExecutableName("ups");
	auto const failure = DAIXUps::PatchTree(ups, bases / "base_fonts_copy",
		current_dir / "ModifiedFiles-Font", current_dir / "Distribute-Font", {".spc"}, false);
	if (!failure.empty()) {
		LOG("ERROR: " + failure, HERE, "Monosuke");
		return EXIT_FAILURE;
	}
	LOG("Patch files generated!", HERE, "Monosuke");
	return EXIT_SUCCESS;
}
