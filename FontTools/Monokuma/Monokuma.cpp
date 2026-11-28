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

#include <iostream>
#include <string>
#include <thread>
#include <chrono>
#include <filesystem>
#include <sstream>
#include <algorithm>
#include <numeric>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <cctype>

#ifdef _WIN32
#include <Windows.h>
#endif

#include "../Common/Common.h"

#ifdef _WIN32
#define CPP20
#endif

#define DISTRIBUTE

void DisplayTime(void);

struct Command {
	std::string Filename = "";
	std::vector<std::string> Arguments = { {} };

	Command() = default;
	Command(std::string const& name, std::vector<std::string> const& arg = {}) {
		this->Filename = name;
		this->Arguments = arg;
	}
	virtual compl Command() = default;
};

int main(int argc, char* argv[]) {

	bool all = false;
	bool report = false;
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
			if (base_repo_name.empty() || base_repo_name == "." || base_repo_name == ".." ||
				!std::all_of(base_repo_name.begin(), base_repo_name.end(), [](unsigned char c) {
					return std::isalnum(c) || c == '-' || c == '_' || c == '.';
				})) {
				LOG("ERROR: --base-repo contains an invalid repository name.", HERE, "Monokuma");
				return EXIT_FAILURE;
			}
		}
		else {
			LOG("ERROR: Unknown argument: " + argument, HERE, "Monokuma");
			return EXIT_FAILURE;
		}
	}

	std::vector<Command> commands{};

	std::string const all_string = all ? EncryptString(" --all") : "";
	std::string const report_string = report ? EncryptString(" >> report.txt") : "";
	std::string const second_part = " part2";

	// GitHub clone
	std::string const monotaro = EncryptString("Monotaro");

	// Unzipper
	std::string const monophanie = EncryptString("Monophanie");

	// Mod the game files
	std::string const monodam = EncryptString("Monodam");

	// Copy the modified files to another folder
	std::string const monokid = EncryptString("Monokid");

#ifdef DISTRIBUTE

	// Create patch
	std::string const monosuke = EncryptString("Monosuke");

#endif

#ifndef _WIN32
	Common::executeBatch("chmod -R +x *");
#endif

	DisplayTime();

	LOG("Checking dependencies:", HERE, "Monokuma");
	// Get info about Git (Ropeway needs it)
	if (Common::executeBatch("git --version") != 0) {
		LOG("ERROR: Git is required by FontTools.", HERE, "Monokuma");
		return EXIT_FAILURE;
	}
	// Get info about .NET (Electrohammer needs it because SPCTool/((old) STXTool) need it)
	if (Common::executeBatch("dotnet --info") != 0) {
		LOG("ERROR: .NET is required by FontTools.", HERE, "Monokuma");
		return EXIT_FAILURE;
	}
	LOG("\n", HERE, "Monokuma");

	commands.push_back({ monotaro, {report_string} });
	commands.push_back({ monophanie, {report_string} });
	commands.push_back({ monodam, {all_string, report_string} });
	commands.push_back({ monokid, {all_string, report_string} });

#ifdef DISTRIBUTE

	commands.push_back({ monosuke, {report_string} });

#endif

	if (commands.empty()) {
		LOG("ERROR: Couldn't find any program to run!", HERE, "Monokuma");
		return EXIT_FAILURE;
	}

	for (auto c : commands) {
#ifdef _WIN32
		c.Filename += ".exe";
#else
		c.Filename = "./" + c.Filename;
#endif
		if (!std::filesystem::exists(c.Filename)) {
			LOG("ERROR: \"" + c.Filename + "\" could not be found!", HERE, "Monokuma");
			LOG("The execution of the program cannot continue.", HERE, "Monokuma");
			return -1;
		}

		if (std::filesystem::exists("ropeway_failed.txt") || std::filesystem::exists("vgit_failed.txt")) {
			LOG("ERROR: Interrupting compilation due to cloning error...", HERE, "Monokuma");
			return EXIT_FAILURE;
		}

		int const status = Common::executeBatch(c.Filename.c_str(), c.Arguments);
		if (status != 0) {
			LOG("ERROR: " + c.Filename + " exited with status " + std::to_string(status) + ".", HERE, "Monokuma");
			return EXIT_FAILURE;
		}
		if (std::filesystem::exists("ropeway_failed.txt") || std::filesystem::exists("vgit_failed.txt")) {
			LOG("ERROR: A tool reported a repository clone failure.", HERE, "Monokuma");
			return EXIT_FAILURE;
		}
	}

	std::filesystem::path const cur = std::filesystem::current_path();

#ifdef _WIN32
	std::filesystem::path const _7za = cur / "7za.exe";

	if (!std::filesystem::exists(_7za)) {
		LOG("ERROR: 7za could not be found!", HERE, "Monokuma");
		return EXIT_FAILURE;
	}
#else
	std::filesystem::path const _7za = "7za";
#endif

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

	// Build and verify a replacement beside the original archive. Never remove
	// the original until the temporary archive has passed 7-Zip's integrity test.
	auto const stamp = std::chrono::high_resolution_clock::now().time_since_epoch().count();
	std::filesystem::path const temporary_archive = v3_base_spc / ("gr_font.tmp." + std::to_string(stamp) + ".7z");
	if (std::filesystem::exists(temporary_archive)) {
		LOG("ERROR: Temporary font archive path already exists.", HERE, "Monokuma");
		return EXIT_FAILURE;
	}

#ifdef _WIN32
	std::string const change_dir = "cd /d \"" + cur_gr_font.string() + "\" && ";
	std::string const seven_zip = "\"" + _7za.string() + "\"";
#else
	std::string const change_dir = "cd \"" + cur_gr_font.string() + "\" && ";
	std::string const seven_zip = "7za";
#endif
	std::string const create_7z = change_dir + seven_zip + " a -t7z \"" + temporary_archive.string() +
		"\" \"v3_font00.stx\" \"v3_font00.srdv\"";
	std::string const test_7z = change_dir + seven_zip + " t \"" + temporary_archive.string() + "\"";

	if (Common::executeBatch(create_7z.c_str()) != 0 || !std::filesystem::is_regular_file(temporary_archive)) {
		std::error_code cleanup_error;
		std::filesystem::remove(temporary_archive, cleanup_error);
		LOG("ERROR: Could not create the temporary gr_font.7z archive; the original archive was kept.", HERE, "Monokuma");
		return EXIT_FAILURE;
	}
	if (Common::executeBatch(test_7z.c_str()) != 0) {
		std::error_code cleanup_error;
		std::filesystem::remove(temporary_archive, cleanup_error);
		LOG("ERROR: Temporary gr_font.7z failed integrity verification; the original archive was kept.", HERE, "Monokuma");
		return EXIT_FAILURE;
	}

#ifdef _WIN32
	if (!MoveFileExW(temporary_archive.c_str(), gr_font.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
		std::error_code cleanup_error;
		std::filesystem::remove(temporary_archive, cleanup_error);
		LOG("ERROR: Could not atomically replace gr_font.7z; the original archive was kept.", HERE, "Monokuma");
		return EXIT_FAILURE;
	}
#else
	std::error_code replace_error;
	std::filesystem::rename(temporary_archive, gr_font, replace_error);
	if (replace_error) {
		std::error_code cleanup_error;
		std::filesystem::remove(temporary_archive, cleanup_error);
		LOG("ERROR: Could not atomically replace gr_font.7z; the original archive was kept.", HERE, "Monokuma");
		return EXIT_FAILURE;
	}
#endif

	LOG("All done!", HERE, "Monokuma");
	LOG("\n", HERE, "Monokuma");

	DisplayTime();
	return EXIT_SUCCESS;
}

void DisplayTime(void) {
#ifdef CPP20
	std::chrono::zoned_time const zt{ "Europe/Amsterdam", std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()) };
	auto const lt = zt.get_local_time();
	auto const tod = lt - std::chrono::floor<std::chrono::days>(lt);
	auto const tm = std::chrono::hh_mm_ss{ tod };
	std::stringstream time_ss{};
	time_ss << tm;
	LOG("\n", HERE, "Monokuma");
	LOG(time_ss.str(), HERE, "Monokuma");
	LOG("\n", HERE, "Monokuma");
#endif
}
