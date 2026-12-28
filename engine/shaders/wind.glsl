#ifndef VLX_WIND_GLSL
#define VLX_WIND_GLSL

#extension GL_EXT_buffer_reference : require

const float k_windLoop = 1024.0;
const float k_farthestLean = 0.35;
const float k_flutterReach = 0.035;
const float k_farthestFlutter = 1.733 * k_flutterReach;

const mat3 k_flutterWaves = mat3(9.1, 5.3, 7.7, -6.9, 8.3, 9.7, 8.9, -7.1, 6.1);

const float k_gustSize = 24.0;
const int k_gustLoop = 128;

struct WindState
{
    vec2 velocity;
    vec2 gustOffset;
    float time;
    float gusts;
    vec2 padding;
};

struct Lean
{
    vec2 tip;
    float speed;
    float padding;
};

struct PlantLeans
{
    Lean now;
    Lean before;
};

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer LeanTable
{
    PlantLeans items[];
};

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer Wind
{
    WindState now;
    WindState before;
    LeanTable leans;
};

struct Plant
{
    vec2 place;
    vec2 root;
    float sway;
    float foot;
    float height;
    bool isField;
};

struct Flutter
{
    vec3 phase;
    float reach;
};

Plant makePlant(vec2 place, vec2 position, float sway, float foot, float signedHeight)
{
    bool isField = signedHeight < 0.0;

    return Plant(place, isField ? position : place, sway, foot, abs(signedHeight), isField);
}

float getFarthestLean(Plant plant)
{
    const float k_softHeight = 1.5;

    return k_farthestLean * (1.0 + 0.8 * max(1.0 - plant.height / k_softHeight, 0.0));
}

float getFarthestTip(Plant plant)
{
    return 1.03 * getFarthestLean(plant) * plant.sway * plant.height;
}

float getTurn(float speed, float time)
{
    const float k_slowest = 6.28318530718 / k_windLoop;

    return round(speed / k_slowest) * k_slowest * time;
}

float swing(float speed, float time, float phase)
{
    return sin(getTurn(speed, time) + phase);
}

float getGustCorner(ivec2 corner, int loop)
{
    uvec2 v = uvec2(corner & (loop - 1)) * 1664525u + 1013904223u;
    v.x += v.y * 1664525u;
    v.y += v.x * 1664525u;
    v ^= v >> 16u;
    v.x += v.y * 1664525u;

    return float(v.x >> 8u) / 16777216.0;
}

float getGustPattern(vec2 place, int loop)
{
    ivec2 corner = ivec2(floor(place));
    vec2 share = smoothstep(0.0, 1.0, fract(place));

    float near = mix(getGustCorner(corner, loop), getGustCorner(corner + ivec2(1, 0), loop), share.x);
    float far = mix(getGustCorner(corner + ivec2(0, 1), loop), getGustCorner(corner + ivec2(1, 1), loop), share.x);
    return mix(near, far, share.y);
}

float getGust(Plant plant, WindState wind)
{
    const int k_smallGusts = 4;
    const float k_tallPlant = 6.0;

    if(wind.gusts == 0.0)
        return 0.0;

    vec2 place = (plant.root - wind.gustOffset) / k_gustSize;
    float pattern = getGustPattern(place, k_gustLoop);

    if(plant.height < k_tallPlant)
        pattern = mix(pattern, getGustPattern(place * float(k_smallGusts), k_gustLoop * k_smallGusts), 0.4 * (1.0 - plant.height / k_tallPlant));

    return wind.gusts * (2.0 * smoothstep(0.2, 0.8, pattern) - 1.0);
}

float getSpeed(WindState wind, float gust)
{
    return length(wind.velocity) * (1.0 + 0.8 * gust);
}

float getPhase(Plant plant)
{
    if(!plant.isField)
        return dot(plant.root, vec2(0.7, 0.9));

    vec2 spot = plant.root / max(plant.height, 1.0);
    return 2.5 * (sin(dot(spot, vec2(0.9, 0.5))) + sin(dot(spot, vec2(-0.6, 1.1))));
}

Lean makeLean(Plant plant, WindState wind)
{
    float gust = getGust(plant, wind);
    float speed = getSpeed(wind, gust);

    if(speed == 0.0)
        return Lean(vec2(0.0), 0.0, 0.0);

    float push = speed * speed / (speed * speed + 16.0 * plant.height);
    float lean = gust > 0.0 ? mix(k_farthestLean, getFarthestLean(plant), gust) : k_farthestLean * (1.0 + 0.7 * gust);
    float roundHeight = exp2(round(log2(plant.height) * 2.0) * 0.5);
    float beat = min(6.0 / sqrt(roundHeight), 10.0);
    float phase = getPhase(plant);

    float along = 0.7 + 0.2 * swing(beat, wind.time, phase) + 0.1 * swing(2.3 * beat, wind.time, 1.7 * phase);
    float across = 0.15 * swing(0.73 * beat, wind.time, 2.1 * phase);
    vec2 direction = wind.velocity / length(wind.velocity);

    vec2 tip = (direction * along + vec2(-direction.y, direction.x) * across) * (push * lean * plant.sway * plant.height);

    return Lean(tip, speed, 0.0);
}

Lean getLean(Wind wind, uint object, Plant plant)
{
    return plant.isField ? makeLean(plant, wind.now) : wind.leans.items[object].now;
}

Lean getPreviousLean(Wind wind, uint object, Plant plant)
{
    return plant.isField ? makeLean(plant, wind.before) : wind.leans.items[object].before;
}

vec3 bend(vec3 position, Plant plant, vec2 tip)
{
    float height = max(position.y - plant.foot, 0.0);
    float share = min(height / plant.height, 1.0);
    vec2 offset = tip * (share * share);

    return vec3(position.x + offset.x, plant.foot + sqrt(max(height * height - dot(offset, offset), 0.0)), position.z + offset.y);
}

vec3 bendNormal(vec3 normal, vec3 position, Plant plant, vec2 tip)
{
    float share = clamp((position.y - plant.foot) / plant.height, 0.0, 1.0);
    vec2 slope = tip * (2.0 * share / plant.height);

    return vec3(normal.x, normal.y - dot(normal.xz, slope), normal.z);
}

Flutter getFlutter(vec3 position, Plant plant, Lean lean, float time, float amount)
{
    const float k_stiffFoot = 0.4;

    if(amount == 0.0)
        return Flutter(vec3(0.0), 0.0);

    vec3 place = position - vec3(plant.place.x, plant.foot, plant.place.y);
    vec3 turns = vec3(getTurn(11.3, time), getTurn(14.9, time), getTurn(18.7, time));
    float share = clamp(place.y / min(k_stiffFoot, plant.height), 0.0, 1.0);
    float burst = 0.65 + 0.35 * swing(1.9, time, dot(place, vec3(1.3, 0.9, 1.7)) + dot(plant.place, vec2(0.7, 0.9)));

    Flutter flutter;
    flutter.phase = place * k_flutterWaves + 2.0 * sin(place.yzx * 3.1 + plant.place.xyx) + turns;
    flutter.reach = amount * min(k_flutterReach, 0.15 * plant.height) * lean.speed / (lean.speed + 6.0) * share * share * burst;
    return flutter;
}

vec3 getOffset(Flutter flutter)
{
    return flutter.reach * sin(flutter.phase);
}

vec3 flutterNormal(vec3 normal, Flutter flutter)
{
    return normal - k_flutterWaves * (flutter.reach * cos(flutter.phase) * normal);
}

#endif
