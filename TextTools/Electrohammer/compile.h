// Team DAIX, 2026
// ELECTROHAMMER — COMPILER INTERFACE
//
// This header declares script-to-STX conversion, SPC insertion, batch
// compilation, and the filename preparation helper used by Electrohammer.

#pragma once

#include <vector>
#include <optional>

#include "Electrohammer.h"
#include "entrymanagement.h"

namespace Compiler {
	std::optional<std::string> CalculateStx(std::string const& txt, std::filesystem::path const& where);
	bool CalculateSpc(std::string const& stx, std::filesystem::path const& program, std::filesystem::path const& where, std::string const& file_to_insert);
	bool Compile(std::filesystem::path const& where, std::vector<EntryMG::Entry>& entries);
	std::string MoveTXTForSTXTool(std::string const& filename, std::filesystem::path const& whereto, bool const& actually_copy = true);
}
