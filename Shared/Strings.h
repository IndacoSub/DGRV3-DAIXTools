#pragma once

#include <algorithm>
#include <string>
#include <string_view>

namespace DAIXStrings {
	inline std::string LowerAscii(std::string_view text) {
		std::string value(text);
		for (char& character : value) {
			if (character >= 'A' && character <= 'Z') character = static_cast<char>(character - 'A' + 'a');
		}
		return value;
	}

	inline bool IsRepositorySegment(std::string_view value) {
		if (value.empty() || value == "." || value == ".." || value.front() == '-') return false;
		return std::all_of(value.begin(), value.end(), [](char character) {
			return (character >= 'A' && character <= 'Z') || (character >= 'a' && character <= 'z') ||
				(character >= '0' && character <= '9') || character == '-' || character == '_' || character == '.';
		});
	}
}
