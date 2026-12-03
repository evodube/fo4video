#pragma once

// Freeze finder. Real Videos marks which of its own steps each thread is in (the Present hook on the render side,
// game tasks such as Maintain on the main side). A background thread watches the frames: when the game stops drawing
// for a few seconds outside a loading screen, it writes one report to RealVideos.log saying which step of ours each
// side is stuck in - or that neither is in our code at all, which points at another mod. It also reports any step of
// ours that takes longer than a few seconds even while frames keep coming.
namespace fv::watch
{
	enum class Side : std::size_t
	{
		kRender,  // the Present hook
		kMain,    // game tasks (Maintain, loading placeholders)
		kCount
	};

	enum class Stage : std::uint8_t
	{
		kNone,
		kPresentOurs,    // our work in the Present hook
		kPresentGame,    // the rest of the Present chain (ENB, ReShade, Menu Framework, the driver), after ours
		kHotkeys,        // reading the keyboard
		kRemote,         // the remote's per-frame check (controller, cursor)
		kMaintain,       // per-second upkeep (menus, light, camera, screens)
		kPlaceholders,   // loading the 40 placeholder textures after a save loads
	};

	// starts the watching thread (once)
	void Start();

	// a new frame reached the Present hook
	void Frame() noexcept;

	// the last menu opened or closed (for the report)
	void MenuEvent(const char* a_name, bool a_opening) noexcept;

	// marks a step for as long as it lives; steps can nest (the outer one comes back when the inner one ends)
	class Scope
	{
	public:
		Scope(Side a_side, Stage a_stage) noexcept;
		~Scope();
		Scope(const Scope&) = delete;
		Scope& operator=(const Scope&) = delete;

	private:
		Side          _side;
		Stage         _previous;
		std::int64_t  _previousSince;
	};
}
