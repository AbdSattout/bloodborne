// CUT fg401_dx12/fg401_support.cpp: (that line only asks for this file's compiler flags)
// The original's look at the PC for AMD's ML-FG (frame_gen.h), without asking for a Radeon RX 9000, which this one may
// not have.
#include "../../../gpu/fg401_dx12/fg401_support.h"
#define IsRx9000(vendor, name) true
#define ProbeFg401 ProbeFg401Any
#define Fg401WindowsSupported Fg401WindowsSupportedAgain
#include "../../../gpu/fg401_dx12/fg401_support.cpp"
