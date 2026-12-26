// Quiet updates from GitHub (updater.cpp).
#pragma once

#ifdef __cplusplus
extern "C"
#endif
// Starts the once-a-boot check on a thread of its own, which waits over
// three minutes before it does anything. Call it once, as the plugin starts.
void startUpdateCheck(void);
