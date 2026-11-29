/// Team DAIX, 2026
// MONOKUMA

// The majority of this code was written between 2020 and 2022

// This tool's purpose is:
// Monokuma is the master controller for the entire FontTools pipeline. It runs
// every FontTools component in the correct canonical order, handles dependency
// checks, and performs final packaging steps for game_resident fonts.
//
// It performs:
//   • Dependency checks (Git, .NET, 7za)
//   • Sequential execution of:
//         Monotaro   — clone/update the configured font repository
//         Monophanie — extract SPCTool/HTFont archives, prepare base fonts
//         Monodam    — compile fonts (HTFont → STX/SRDV → SPC insertion)
//         Monokid    — filter SPCs, keep only modified ones
//         Monosuke   — generate UPS patches (if DISTRIBUTE enabled)
//   • Final packaging of v3_font00.stx and v3_font00.srdv into gr_font.7z
//     inside the configured base-content repository's base_spc folder
//
// Monokuma is the FontTools equivalent of Pianist from ImageTools. It ensures
// that all font compilation steps run in the correct order and that the final
// distributable artifacts are produced cleanly and reproducibly.

#include "../Common/Common.h"
#include "../../Shared/Archive.h"
#include "../../Shared/Pipeline.h"
#include "../../Shared/Strings.h"

int main(int argc, char* argv[]) {

	bool all = false;
	std::string base_repo_name = Cloud::text_repo_name;

	for (int index = 1; index < argc; ++index) {
		std::string const argument = argv[index] ? argv[index] : "";
		if (argument == "--all") {
			all = true;
		}
		else if (argument == "--base-repo") {
			if (index + 1 >= argc || !argv[index + 1]) {
				LOG("ERROR: --base-repo requires a repository name.", HERE, "Monokuma");
				return EXIT_FAILURE;
			}
			base_repo_name = argv[++index];
			if (!DAIXStrings::IsRepositorySegment(base_repo_name)) {
				LOG("ERROR: --base-repo contains an invalid repository name.", HERE, "Monokuma");
				return EXIT_FAILURE;
			}
		}
		else {
			LOG("ERROR: Unknown argument: " + argument, HERE, "Monokuma");
			return EXIT_FAILURE;
		}
	}

#ifndef _WIN32
	Common::executeBatch("chmod -R +x *");
#endif

	DAIXPipeline::DisplayTime("Monokuma");
	if (!DAIXPipeline::CheckDependencies("Monokuma", true)) return EXIT_FAILURE;

	std::vector<std::string> const arguments = all ? std::vector<std::string>{"--all"} : std::vector<std::string>{};
	DAIXPipeline::Options pipeline{{"ropeway_failed.txt", "vgit_failed.txt"}};
	pipeline.forward_exit_code = false;
	pipeline.check_after_step = true;
	pipeline.missing_executable_status = -1;
	int const status = DAIXPipeline::RunSteps({
		{"Monotaro", {}}, {"Monophanie", {}}, {"Monodam", arguments}, {"Monokid", arguments}, {"Monosuke", {}}
	}, pipeline, "Monokuma");
	if (status != 0) return status;

	auto const cur = std::filesystem::current_path();
	auto const seven_zip = DAIXArchive::SevenZipExecutable(cur);

	// Locate the main DGRV3 repository from TextTools (NOT DGRV3-Font)
	std::filesystem::path const dgrv3 = cur / base_repo_name;
	if (!std::filesystem::is_directory(dgrv3)) {
		LOG("ERROR: Base asset repository is missing: " + dgrv3.string(), HERE, "Monokuma");
		return EXIT_FAILURE;
	}

	// Locate base_spc and the existing gr_font.7z inside the main repo
	std::filesystem::path const v3_base_spc = dgrv3 / "base_spc";
	std::filesystem::path const gr_font = v3_base_spc / "gr_font.7z";

	// Locate the newly compiled font00 files inside DGRV3-Font
	std::filesystem::path const cur_font = cur / Cloud::font_repo_name;
	if (!std::filesystem::is_directory(cur_font)) {
		LOG("ERROR:" + cur_font.string() + " could not be found!", HERE, "Monokuma");
		return EXIT_FAILURE;
	}

	std::filesystem::path const cur_gr = cur_font / "game_resident";
	std::filesystem::path const cur_gr_font = cur_gr / "game_resident_US_DEC";
	std::filesystem::path const new_stx = cur_gr_font / "v3_font00.stx";
	std::filesystem::path const new_srdv = cur_gr_font / "v3_font00.srdv";

	if (!std::filesystem::is_regular_file(new_stx) || !std::filesystem::is_regular_file(new_srdv)) {
		LOG("ERROR: Font compiler did not produce both v3_font00 files.", HERE, "Monokuma");
		return EXIT_FAILURE;
	}

	// Build and verify the archive beside the destination before replacing it.
	std::error_code error;
	DAIXFiles::TemporaryDirectory staging(v3_base_spc, error);
	if (error) {
		LOG("ERROR: Could not prepare a temporary font archive: " + error.message(), HERE, "Monokuma");
		return EXIT_FAILURE;
	}

	auto const temporary = staging.path() / "gr_font.7z";
	auto const archive = DAIXProcess::PathArgument(temporary);
	DAIXProcess::Options options;
	options.working_directory = cur_gr_font;
	if (DAIXProcess::RunProgram(seven_zip, {"a", "-t7z", archive, "v3_font00.stx", "v3_font00.srdv"}, options) != 0 ||
		!std::filesystem::is_regular_file(temporary)) {
		LOG("ERROR: Could not create the temporary gr_font.7z archive; the original archive was kept.", HERE, "Monokuma");
		return EXIT_FAILURE;
	}
	if (DAIXProcess::RunProgram(seven_zip, {"t", archive}, options) != 0) {
		LOG("ERROR: Temporary gr_font.7z failed integrity verification; the original archive was kept.", HERE, "Monokuma");
		return EXIT_FAILURE;
	}
	if (!DAIXFiles::ReplaceFile(temporary, gr_font, error)) {
		LOG("ERROR: Could not replace gr_font.7z: " + error.message(), HERE, "Monokuma");
		return EXIT_FAILURE;
	}

	LOG("All done!", HERE, "Monokuma");
	LOG("\n", HERE, "Monokuma");

	DAIXPipeline::DisplayTime("Monokuma");
	return EXIT_SUCCESS;
}
