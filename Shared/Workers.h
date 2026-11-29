#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <exception>
#include <thread>
#include <vector>

namespace DAIXWorkers {
	template<class Work, class ReportError>
	bool Run(std::size_t count, std::size_t limit, Work work, ReportError report_error) {
		if (count == 0) return true;
		auto const available = (std::max)(1u, std::thread::hardware_concurrency());
		auto const worker_count = (std::min)({count, limit, static_cast<std::size_t>(available)});
		std::atomic<std::size_t> next{0};
		std::atomic_bool succeeded{true};
		auto const run = [&] {
			try {
				while (succeeded.load()) {
					auto const index = next.fetch_add(1);
					if (index >= count) return;
					if (!work(index)) {
						succeeded.store(false);
						return;
					}
				}
			}
			catch (std::exception const& error) {
				succeeded.store(false);
				report_error(error.what());
			}
			catch (...) {
				succeeded.store(false);
				report_error("Unknown worker error.");
			}
		};
		if (worker_count <= 1) run();
		else {
			std::vector<std::jthread> workers;
			workers.reserve(worker_count);
			try {
				for (std::size_t index = 0; index < worker_count; ++index) workers.emplace_back(run);
			}
			catch (std::exception const& error) {
				succeeded.store(false);
				report_error(error.what());
			}
		}
		return succeeded.load();
	}
}
