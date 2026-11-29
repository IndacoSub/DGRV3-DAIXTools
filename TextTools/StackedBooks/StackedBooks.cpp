// Team DAIX, 2026
// STACKEDBOOKS

// The majority of this code was written between 2020 and 2022

// This tool's purpose is to:
// Literally just run HiddenDoor

#include "../Common/Common.h"
#include "../../Shared/Pipeline.h"

int main(int argc, char* argv[]) {
	LOG("Starting", HERE, "StackedBooks");
	return DAIXPipeline::RunSteps({{"HiddenDoor", std::vector<std::string>(argv + 1, argv + argc)}}, {}, "StackedBooks");
}
