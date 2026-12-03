#include "Watchdog.h"

#include "MenuWatch.h"

namespace fv::watch
{
	namespace
	{
		constexpr auto kStallAfter = 5s;  // no frame for this long (outside loading screens) = a freeze worth reporting
		constexpr auto kSlowStep = 3s;    // one step of ours taking this long is reported even while frames come

		std::int64_t Now() noexcept
		{
			return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
		}

		struct Slot
		{
			std::atomic<Stage>        stage{ Stage::kNone };
			std::atomic<std::int64_t> since{ 0 };   // ms, when that stage began
			std::atomic<DWORD>        thread{ 0 };  // the thread in it
		};

		std::array<Slot, static_cast<std::size_t>(Side::kCount)> g_slots;
		std::atomic<std::int64_t>                                g_lastFrame{ 0 };
		std::atomic<std::uint64_t>                               g_frames{ 0 };

		// last menu event (written on the UI's thread, read by the watcher: a small copy under a lock)
		std::mutex  g_menuLock;
		std::string g_lastMenu = "none yet";

		const char* Name(Stage a_stage)
		{
			switch (a_stage) {
			case Stage::kNone: return "not in Real Videos' code";
			case Stage::kPresentOurs: return "Real Videos' frame work (Present hook)";
			case Stage::kPresentGame: return "the rest of the Present chain after Real Videos (ENB / ReShade / Menu Framework / driver)";
			case Stage::kHotkeys: return "Real Videos reading the keyboard";
			case Stage::kRemote: return "Real Videos' remote check (controller / cursor)";
			case Stage::kMaintain: return "Real Videos' upkeep (Maintain)";
			case Stage::kPlaceholders: return "Real Videos loading its placeholder textures";
			}
			return "?";
		}

		std::string Describe(Side a_side, std::int64_t a_now)
		{
			const auto& s = g_slots[static_cast<std::size_t>(a_side)];
			const auto  stage = s.stage.load();
			if (stage == Stage::kNone) {
				return Name(stage);
			}
			return std::format("{} for {:.1f}s (thread {})", Name(stage), static_cast<double>(a_now - s.since.load()) / 1000.0, s.thread.load());
		}

		std::string LastMenu()
		{
			std::scoped_lock lock(g_menuLock);
			return g_lastMenu;
		}

		void Watch()
		{
			bool stalled = false;
			std::int64_t stallStart = 0;
			std::array<std::int64_t, static_cast<std::size_t>(Side::kCount)> slowReported{};
			for (;;) {
				std::this_thread::sleep_for(500ms);
				const auto now = Now();
				const auto last = g_lastFrame.load();
				if (last == 0) {
					continue;  // no frame yet
				}

				// one step of ours running long
				for (std::size_t i = 0; i < g_slots.size(); ++i) {
					const auto& s = g_slots[i];
					const auto  stage = s.stage.load();
					const auto  since = s.since.load();
					if (stage != Stage::kNone && stage != Stage::kPresentGame && now - since >= kSlowStep.count() * 1000 &&
						slowReported[i] != since) {
						slowReported[i] = since;
						log::warn("watchdog: {} has not returned for {:.1f}s (thread {}); last menu event: {}", Name(stage),
							static_cast<double>(now - since) / 1000.0, s.thread.load(), LastMenu());
					}
				}

				// no frames
				const bool loading = menus::Open(menus::kLoading);
				const auto quiet = now - last;
				if (!stalled && !loading && quiet >= std::chrono::duration_cast<std::chrono::milliseconds>(kStallAfter).count()) {
					stalled = true;
					stallStart = last;
					log::warn("watchdog: no new frame for {:.1f}s (game frozen?). Render side: {}. Main side: {}. Last menu event: {}. Frames so far: {}",
						static_cast<double>(quiet) / 1000.0, Describe(Side::kRender, now), Describe(Side::kMain, now), LastMenu(), g_frames.load());
				} else if (stalled && quiet < 1000) {
					stalled = false;
					log::info("watchdog: frames again after {:.1f}s", static_cast<double>(last - stallStart) / 1000.0);
				}
			}
		}
	}

	void Start()
	{
		static std::once_flag once;
		std::call_once(once, []() {
			std::thread(Watch).detach();
			log::info("watchdog: started (reports a freeze of {}s+ outside loading screens, and any step of ours slower than {}s)",
				kStallAfter.count(), kSlowStep.count());
		});
	}

	void Frame() noexcept
	{
		g_lastFrame.store(Now(), std::memory_order_relaxed);
		g_frames.fetch_add(1, std::memory_order_relaxed);
	}

	void MenuEvent(const char* a_name, bool a_opening) noexcept
	{
		try {
			std::scoped_lock lock(g_menuLock);
			g_lastMenu = std::format("{} {}", a_name ? a_name : "?", a_opening ? "opened" : "closed");
		} catch (...) {
		}
	}

	Scope::Scope(Side a_side, Stage a_stage) noexcept :
		_side(a_side)
	{
		auto& s = g_slots[static_cast<std::size_t>(a_side)];
		_previous = s.stage.load(std::memory_order_relaxed);
		_previousSince = s.since.load(std::memory_order_relaxed);
		s.thread.store(::GetCurrentThreadId(), std::memory_order_relaxed);
		s.since.store(Now(), std::memory_order_relaxed);
		s.stage.store(a_stage, std::memory_order_release);
	}

	Scope::~Scope()
	{
		auto& s = g_slots[static_cast<std::size_t>(_side)];
		s.since.store(_previousSince, std::memory_order_relaxed);
		s.stage.store(_previous, std::memory_order_release);
	}
}
