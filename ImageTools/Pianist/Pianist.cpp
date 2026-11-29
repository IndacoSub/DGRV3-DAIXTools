// Team DAIX, 2026
// PIANIST

// The majority of this code was written between 2020 and 2022

// This tool's purpose is to:
// Run every other program in the designated order

#include "../Common/Common.h"
#include "../../Shared/Pipeline.h"

int main() {
#ifndef _WIN32
	Common::executeBatch("chmod -R +x *");
#endif

	DAIXPipeline::DisplayTime("Pianist");
	DAIXPipeline::CheckDependencies("Pianist", false);
	int const status = DAIXPipeline::RunSteps({
		{"Adventurer", {}}, {"Inventor", {}}, {"Maid", {}}, {"TennisPro", {}}, {"Detective", {}}
	}, {{"adventurer_failed.txt", "vgit_failed.txt"}}, "Pianist");
	if (status != 0) return status;

	LOG("All done!", HERE, "Pianist");
	LOG("\n", HERE, "Pianist");
	DAIXPipeline::DisplayTime("Pianist");
	return EXIT_SUCCESS;
}
