// Team DAIX, 2026
#pragma once

#include "Process.h"

#include <charconv>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

namespace GitAuth {
	struct Credentials {
		std::string username;
		std::string token;
	};

	namespace Detail {
		inline Credentials configured;
		inline std::mutex credentials_mutex;
	}

	inline void SetCredentials(std::string const& username, std::string const& token) {
		std::lock_guard<std::mutex> lock(Detail::credentials_mutex);
		Detail::configured = {username, token};
	}

	inline Credentials GetCredentials() {
		std::lock_guard<std::mutex> lock(Detail::credentials_mutex);
		return Detail::configured;
	}

	inline std::string Base64(std::string const& input) {
		static constexpr char alphabet[] =
			"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
		std::string encoded;
		unsigned int buffer = 0;
		int bits = -6;
		for (unsigned char byte : input) {
			buffer = (buffer << 8) | byte;
			bits += 8;
			while (bits >= 0) {
				encoded.push_back(alphabet[(buffer >> bits) & 0x3f]);
				bits -= 6;
			}
		}
		if (bits > -6) encoded.push_back(alphabet[((buffer << 8) >> (bits + 8)) & 0x3f]);
		while (encoded.size() % 4) encoded.push_back('=');
		return encoded;
	}

	namespace Detail {
		inline bool PrepareGit(DAIXProcess::Options& options, Credentials const& credentials) {
			options.environment.emplace_back("GIT_TERMINAL_PROMPT", "0");
			if (credentials.username.empty() || credentials.token.empty()) return true;

			// Git reads this configuration from the child's environment only.
#ifdef _WIN32
			char* config_count = nullptr;
			auto const status = _dupenv_s(&config_count, nullptr, "GIT_CONFIG_COUNT");
			std::unique_ptr<char, decltype(&std::free)> const owned_count(config_count, &std::free);
			if (status != 0) return false;
			auto const* inherited = owned_count.get();
#else
			auto const* inherited = std::getenv("GIT_CONFIG_COUNT");
#endif
			std::string_view count = inherited ? inherited : "0";
			for (auto const& [key, value] : options.environment) {
				if (key == "GIT_CONFIG_COUNT") count = value ? std::string_view(*value) : "0";
			}
			unsigned int existing = 0;
			if (!count.empty()) {
				auto const end = count.data() + count.size();
				auto const result = std::from_chars(count.data(), end, existing);
				if (result.ec != std::errc{} || result.ptr != end || existing > 10000) return false;
			}

			auto const index = std::to_string(existing);
			options.environment.emplace_back("GIT_CONFIG_KEY_" + index, "http.https://github.com/.extraheader");
			options.environment.emplace_back("GIT_CONFIG_VALUE_" + index,
				"AUTHORIZATION: basic " + Base64(credentials.username + ":" + credentials.token));
			options.environment.emplace_back("GIT_CONFIG_COUNT", std::to_string(existing + 1));
			return true;
		}

		inline std::vector<std::string> GitArguments(std::vector<std::string> const& arguments) {
			// An empty helper clears the credential helpers inherited from Git configuration.
			std::vector<std::string> result{"-c", "credential.helper="};
			result.insert(result.end(), arguments.begin(), arguments.end());
			return result;
		}
	}

	inline int Run(Credentials const& credentials, std::vector<std::string> const& arguments,
		DAIXProcess::Options options = {}) {
		if (!Detail::PrepareGit(options, credentials)) {
			std::cerr << "Invalid Git configuration environment." << std::endl;
			return -1;
		}
		return DAIXProcess::RunProgram("git", Detail::GitArguments(arguments), options);
	}

	inline int Run(std::vector<std::string> const& arguments, DAIXProcess::Options options = {}) {
		return Run(GetCredentials(), arguments, std::move(options));
	}

	inline DAIXProcess::CapturedOutput Capture(Credentials const& credentials,
		std::vector<std::string> const& arguments, DAIXProcess::Options options = {}) {
		if (!Detail::PrepareGit(options, credentials)) {
			std::cerr << "Invalid Git configuration environment." << std::endl;
			return {};
		}
		return DAIXProcess::CaptureProgram("git", Detail::GitArguments(arguments), std::move(options));
	}

	inline DAIXProcess::CapturedOutput Capture(std::vector<std::string> const& arguments,
		DAIXProcess::Options options = {}) {
		return Capture(GetCredentials(), arguments, std::move(options));
	}

	inline int RunCurl(Credentials const& credentials, std::vector<std::string> const& arguments) {
		if (credentials.username.empty() || credentials.token.empty()) return -1;

		std::vector<std::string> curl_arguments{"--config", "-"};
		curl_arguments.insert(curl_arguments.end(), arguments.begin(), arguments.end());
		DAIXProcess::Options options;
		options.input = "header = \"Authorization: Basic " +
			Base64(credentials.username + ":" + credentials.token) + "\"\n";
		return DAIXProcess::RunProgram("curl", curl_arguments, options);
	}

	inline int RunCurl(std::vector<std::string> const& arguments) {
		return RunCurl(GetCredentials(), arguments);
	}
}
