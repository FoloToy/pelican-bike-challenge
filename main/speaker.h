#pragma once

// Start once after initializing the shared bus. Only the worker touches the codec.
void speaker_start(void);

// Nonblocking commands, in task context. Volume may be set before startup.
// Default 70%, clamped at 100%. Zero also discards all active and pending sounds.
void speaker_set_volume(unsigned percent);
void speaker_preview(void);
void speaker_silence(void);
