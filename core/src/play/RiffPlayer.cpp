#include <tkt/RiffPlayer.h>

namespace tkt {

// Plays nothing, until the real one is here.
class RiffPlayer::Program {};
struct RiffPlayer::State {};

void RiffPlayer::ProgramDeleter::operator() (const Program* p) const noexcept { delete p; }
RiffPlayer::ProgramPtr RiffPlayer::compile (const Riff&, const Riff*, const Tuning&, const Tuning&) { return ProgramPtr (new Program); }
RiffPlayer::RiffPlayer() : state_ (std::make_unique<State>()) {}
RiffPlayer::~RiffPlayer() = default;
void RiffPlayer::prepare (double) noexcept {}
void RiffPlayer::reset() noexcept {}
void RiffPlayer::use (const Program*) noexcept {}
void RiffPlayer::keyDown (int, int, float) noexcept {}
void RiffPlayer::keyUp (int, int) noexcept {}
void RiffPlayer::allKeysUp (int) noexcept {}
bool RiffPlayer::isPlaying() const noexcept { return false; }
double RiffPlayer::position() const noexcept { return -1; }
void RiffPlayer::process (int, double, double, bool, float, PerformanceSink&, PerformanceSink&) noexcept {}

} // namespace tkt
