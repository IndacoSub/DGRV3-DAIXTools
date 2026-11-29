// Team DAIX, 2026
// DETECTIVE

// The majority of this code was written between 2020 and 2022

// Compare the original containers with the files produced by Maid/TennisPro
// at matching paths and write the UPS patches into Distribute-GFX.

#include "../Common/Config.h"
#include "../Common/AssetLayout.h"
#include "../../Shared/Ups.h"

int main() {
	auto const current_dir = std::filesystem::current_path();
	Configuration::ReadConfig(current_dir / "ImageConfig.config");
	Configuration::ViewDebugCurrentConfig();

	bool const use_switch = Configuration::ConfigMap["UseSwitchConfiguration"];
	auto const layout = ImageAssets::SelectLayout(use_switch, Configuration::ConfigMap["UseXboxConfiguration"]);
	auto const bases = current_dir / layout.graphics_repository / layout.base_folder;
	auto const ups = bases / DAIXProcess::ExecutableName("ups");
	auto const modified = current_dir / "ModifiedFiles-GFX";
	auto const output = current_dir / "Distribute-GFX";
	auto const originals = bases / "danganronpa_files_copy";
	auto const failure = use_switch
		? DAIXUps::PatchTree(ups, originals, modified, output, {".ab", ".assets"}, true)
		: DAIXUps::PatchTree(ups, originals, modified, output, {".spc"}, true);
	if (!failure.empty()) {
		LOG("ERROR: " + failure, HERE, "Detective");
		return EXIT_FAILURE;
	}
	LOG("Patch files generated!", HERE, "Detective");
	return EXIT_SUCCESS;
}
