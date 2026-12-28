// How Sony's modules take numbers with decimals: in the FPU's registers. The SDK
// may be built to pass them elsewhere (its "softfp" builds), and then Sony's code
// reads whatever was left there: up to 1.0 that was the wait before Restart's
// size, place and hiding. So each type of a Sony function with a float among its
// arguments, or coming back, ends in this. tests/calls checks every make that
// they do.
#pragma once
#define SONY_FLOATS __attribute__((pcs("aapcs-vfp")))
