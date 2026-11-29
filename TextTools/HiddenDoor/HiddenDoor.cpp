// Team DAIX, 2026
// HIDDENDOOR

// The majority of this code was written between 2020 and 2022

// This tool's purpose is to:
// Run every other program except for StackedBooks, in the designated order

#include <string_view>

#include "../Common/Common.h"
#include "../../Shared/Pipeline.h"

int main(int argc, char* argv[]) {
	std::vector<std::string> const args(argv + 1, argv + argc);
	auto const has = [&](std::string_view flag) {
		return std::find(args.begin(), args.end(), flag) != args.end();
	};
	std::vector<std::string> const all = has("--all") ? std::vector<std::string>{"--all"} : std::vector<std::string>{};

#ifndef _WIN32
	Common::executeBatch("chmod -R +x *");
#endif

	DAIXPipeline::DisplayTime("HiddenDoor");
	DAIXPipeline::CheckDependencies("HiddenDoor", false);
	std::vector<DAIXPipeline::Step> commands;
	if (!has("--skip-ropeway")) commands.push_back({"Ropeway", {}});
	commands.insert(commands.end(), {
		{"CrammedPiranhas", {}}, {"MarkerStone", all}, {"Necronomicon", all}, {"Bugvac", {}},
		{"HydraulicPress", {}}, {"PoolRules", {}}, {"Electrohammer", all}, {"Crossbow", {}},
		{"CrammedPiranhas", {"part2"}}, {"WhiteSheet", {}}, {"Crossbow", {"part2"}}
	});
	auto hash_part2 = all;
	hash_part2.push_back("part2");
	commands.push_back({"Necronomicon", std::move(hash_part2)});
	commands.push_back({"WhiteSheet", {"part2"}});

	DAIXPipeline::Options options{{"ropeway_failed.txt", "vgit_failed.txt"}};
	options.append_report = has("--report");
	int const status = DAIXPipeline::RunSteps(commands, options, "HiddenDoor");
	if (status != 0) return status;

	LOG("All done!", HERE, "HiddenDoor");
	LOG("\n", HERE, "HiddenDoor");
	DAIXPipeline::DisplayTime("HiddenDoor");
	return EXIT_SUCCESS;
}
