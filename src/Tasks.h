#pragma once

// Runs work on the game's task queue (F4SE's AddTask) without ever calling AddTask ourselves on the thread that's
// drawing a frame.
//
// F4SE runs the queued tasks while it holds the queue's lock, and AddTask takes that same lock. A task from another
// mod (LooksMenu rebuilding the body for a tattoo) can wait for the frame to finish while it holds that lock. If the
// frame is at that moment inside our Present hook - or the remote, which Menu Framework draws from Present too -
// calling AddTask there waits for the lock: each waits on the other and the game freezes for good.
//
// Post() only puts the work in our own list (never waits on the game); a thread of ours hands it to F4SE, and if that
// has to wait for the lock, only our thread waits. Order is kept.
namespace fv::tasks
{
	void Post(std::function<void()> a_fn);

	// drop-in for F4SE::GetTaskInterface(): ...->AddTask(fn) goes through Post
	struct Queue_t
	{
		void AddTask(std::function<void()> a_fn) const { Post(std::move(a_fn)); }
	};

	inline const Queue_t* Queue() noexcept
	{
		static constexpr Queue_t queue{};
		return &queue;
	}
}
