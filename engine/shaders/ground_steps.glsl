#ifndef VLX_GROUND_STEPS_GLSL
#define VLX_GROUND_STEPS_GLSL

layout(constant_id = 5) const bool k_ground = false;

vec2 groundStepX = vec2(0.0);
vec2 groundStepY = vec2(0.0);

void setGroundSteps(vec2 stepX, vec2 stepY)
{
    groundStepX = stepX;
    groundStepY = stepY;
}

#endif
