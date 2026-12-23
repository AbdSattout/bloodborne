// The SDKs and the shaders of gpu/upscaler*.blood, by gpu/world.blood.
#include "port_gpu.h"
#include "upscaler_sdks.h"
extern "C" void bb_gpu_upscaler_doors(u64 (*doors)[75]) { Vulkan::UpscalerDoors::Sdks(*doors); }
