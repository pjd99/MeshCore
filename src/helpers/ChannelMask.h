#pragma once

#include <stddef.h>
#include <stdint.h>

// A set of group channel indexes (0..63) as a bitmask: bit n = channel n.
// Plain C++ (no Arduino dependencies) so it can be unit tested on the host.

/**
 * Parses "all", "none", or a comma separated list of channel indexes, eg. "0,3, 5".
 * "all" selects channels 0..num_channels-1. Every listed index must be < num_channels (max 64).
 * Returns false (leaving mask untouched) if the text is invalid.
 */
bool parseChannelMask(const char* text, uint8_t num_channels, uint64_t& mask);

// Writes "none", or the channel indexes as a comma separated list, eg. "0,3,5".
// Returns false if buf is too small (buf is then truncated, but still null terminated).
bool formatChannelMask(uint64_t mask, char* buf, size_t buf_size);
