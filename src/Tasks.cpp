#include "Tasks.h"

namespace fv::tasks
{
	namespace
	{
		std::mutex                        g_lock;  // only guards our list; never held while calling into the game
		std::condition_variable           g_ready;
		std::deque<std::function<void()>> g_queue;

		void Forward()
		{
			for (;;) {
				std::deque<std::function<void()>> batch;
				{
					std::unique_lock lock(g_lock);
					g_ready.wait(lock, [] { return !g_queue.empty(); });
					batch.swap(g_queue);
				}
				auto* tasks = F4SE::GetTaskInterface();
				for (auto& fn : batch) {
					if (tasks) {
						tasks->AddTask(std::move(fn));  // may wait for F4SE's lock: fine, this is our own thread
					}
				}
			}
		}
	}

	void Post(std::function<void()> a_fn)
	{
		if (!a_fn) {
			return;
		}
		static std::once_flag once;
		std::call_once(once, []() { std::thread(Forward).detach(); });
		{
			std::scoped_lock lock(g_lock);
			g_queue.push_back(std::move(a_fn));
		}
		g_ready.notify_one();
	}
}
