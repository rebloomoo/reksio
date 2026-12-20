#pragma once
// background jobs for decoding (sounds, animation frames); runs them inline on the web
#include <functional>

namespace bloomoo::platform {

// queued, run by two worker threads in order; urgent jobs (sounds about to play) go first
void runInBackground(std::function<void()> job, bool urgent = false);
// a sound's decode, which touches nothing but its own sound: on the single thread web build these also run
// while a long load yields (pumpSoundJobs), so the music decodes on through it
void runSoundInBackground(std::function<void()> job);
void pumpSoundJobs(double budgetMs);
// true when jobs run apart from the caller: worker threads natively, sliced into the main
// loop on the web (see pumpJobs)
bool backgroundJobs();
// web: runs queued jobs until the queue is empty or the budget is spent; natively a no-op
void pumpJobs(double budgetMs);
// web: runs one queued job (for a caller that must wait on one); natively false
bool runOneJob();
// nothing queued and no job running (the workers wait for work)
bool jobsIdle();
// starts the worker threads now instead of with the first job
void startJobs();
// the end of the process's game on the web: the workers leave, nothing runs in the background after this
void stopJobs();

// long synchronous work (file loads, decodes) calls this between steps; on the web, once more
// than a few ms went by since the last browser frame, the handler shows the last picture
// again and waits for the next frame (the caller's pass just pauses, the game clock is held)
void maybeYield();
void setYieldHandler(std::function<void()> h);
// the main loop marks each browser frame it hands back
void markFrameYielded();
// web: the screen's refresh interval as the main loop sees it. a yield comes after half of it (8 ms at most):
// on a 120 hz screen a slice of 8 ms is a whole frame
void setFrameMs(double ms);

}
