#ifndef FF_V3_KERNEL_H
#define FF_V3_KERNEL_H

#include <stdint.h>

// Camera uses ff_cam_to_params. Unneeded output buffers may be NULL.
void ff_render_heaven_sanctuary(
    const float* cfg, const float* camera, int32_t threads,
    uint8_t* full_rgba, uint8_t* clouds_rgb, uint8_t* base_rgba,
    uint8_t* front_rail_rgba, uint8_t* glow_rgba
);

#endif
