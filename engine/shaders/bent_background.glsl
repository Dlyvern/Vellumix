#ifndef VLX_BENT_BACKGROUND_GLSL
#define VLX_BENT_BACKGROUND_GLSL

#include "bindless.glsl"
#include "constants.glsl"

const uint k_insideSteps = 12u;
const uint k_outsideSteps = 40u;
const uint k_refineSteps = 5u;
const uint k_blendTaps = 16u;
const float k_largestBlend = 24.0;
const float k_inFront = 1.01;
const float k_touching = 0.02;
const float k_sameSurface = 0.9;
const float k_edgeFade = 6.0;
const float k_ballDepth = 2.0;
const float k_ballMargin = 1.06;
const float k_thinWall = 0.15;
const float k_leastCosine = 0.05;
const float k_steepestExit = 0.9999;

struct Curvature
{
    vec3 axes[2];
    vec2 amount;
};

struct BentRay
{
    vec3 entry;
    vec3 exit;
    vec3 direction;
    float pathShare;
};

struct BentBackground
{
    vec3 color;
    float share;
    float insideShare;
};

struct Background
{
    uint picture;
    uint surfaces;
    float closenessScale;
    float closenessOffset;
};

struct Search
{
    float front;
    bool found;
    bool covered;
    bool hidden;
    float cover;
    float nearestShown;
    vec4 hit;
    vec2 lastFree;
};

float mirrorOf(float refraction)
{
    float ratio = (refraction - 1.0) / (refraction + 1.0);
    return ratio * ratio;
}

Curvature findCurvature(vec3 normal, vec3 position)
{
    vec3 u = normalize(cross(abs(normal.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0), normal));
    vec3 v = cross(normal, u);
    vec3 movedX = dFdx(position);
    vec3 movedY = dFdy(position);
    vec3 turnedX = dFdx(normal);
    vec3 turnedY = dFdy(normal);

    mat2 moved = mat2(dot(movedX, u), dot(movedX, v), dot(movedY, u), dot(movedY, v));
    mat2 turned = mat2(dot(turnedX, u), dot(turnedX, v), dot(turnedY, u), dot(turnedY, v));
    float area = determinant(moved);

    if(abs(area) <= 1e-4 * dot(movedX, movedX) + 1e-20)
        return Curvature(vec3[2](u, v), vec2(0.0));

    mat2 bend = turned * inverse(moved);
    float across = 0.5 * (bend[0][1] + bend[1][0]);
    float middle = 0.5 * (bend[0][0] + bend[1][1]);
    float gap = 0.5 * (bend[0][0] - bend[1][1]);
    float range = sqrt(gap * gap + across * across);

    if(range <= 1e-6)
        return Curvature(vec3[2](u, v), vec2(middle));

    float angle = 0.5 * atan(across, gap);
    vec3 first = u * cos(angle) + v * sin(angle);

    return Curvature(vec3[2](first, cross(normal, first)), vec2(middle + range, middle - range));
}

BentRay bendRay(vec3 position, vec3 view, vec3 normal, vec3 smoothNormal, Curvature curvature, float refraction, float thickness)
{
    vec3 inside = refract(-view, normal, 1.0 / refraction);
    float cosine = max(-dot(inside, smoothNormal), k_leastCosine);
    vec2 sideways = vec2(dot(inside, curvature.axes[0]), dot(inside, curvature.axes[1]));
    vec2 depth = min(curvature.amount * thickness * k_ballMargin, k_ballDepth);
    float path = thickness * cosine / (cosine * cosine + dot(clamp(depth - 1.0, 0.0, 1.0), sideways * sideways));

    vec2 roundBack = depth * max(depth - 1.0, 0.0);
    vec2 wallBack = depth * (1.0 - smoothstep(k_thinWall, 2.0 * k_thinWall, abs(depth)));
    vec2 tilt = path / thickness * sideways * (roundBack - wallBack);
    tilt *= min(1.0, k_steepestExit / max(length(tilt), 1e-6));

    vec3 exitNormal = curvature.axes[0] * tilt.x + curvature.axes[1] * tilt.y - smoothNormal * sqrt(1.0 - dot(tilt, tilt));
    vec3 outside = refract(inside, -exitNormal, refraction);

    if(outside == vec3(0.0))
        outside = normalize(inside - exitNormal * dot(inside, exitNormal));

    return BentRay(position, position + inside * path, outside, path / thickness);
}

vec2 getSize(Background background)
{
    return vec2(textureSize(sampler2D(textures[background.picture], samplers[k_samplerNearestClamp]), 0));
}

ivec2 findPixel(Background background, vec2 uv)
{
    vec2 size = getSize(background);
    return ivec2(clamp(uv * size, vec2(0.0), size - 1.0));
}

vec3 loadPicture(Background background, vec2 uv)
{
    return texelFetch(sampler2D(textures[background.picture], samplers[k_samplerNearestClamp]), findPixel(background, uv), 0).rgb;
}

vec4 toCloseness(Background background, vec4 depth)
{
    return mix(max(depth * background.closenessScale + background.closenessOffset, 0.0), vec4(0.0), equal(depth, vec4(1.0)));
}

float loadCloseness(Background background, vec2 uv)
{
    float depth = texelFetch(sampler2D(textures[background.surfaces], samplers[k_samplerNearestClamp]), findPixel(background, uv), 0).r;
    return toCloseness(background, vec4(depth)).x;
}

vec4 toScreen(vec4 clip, float way)
{
    return vec4(clip.xy / clip.w * 0.5 + 0.5, 1.0 / clip.w, way);
}

vec4 stayInFront(vec4 from, vec4 to)
{
    float least = from.w * 0.05;
    return to.w >= least ? to : mix(from, to, (from.w - least) / (from.w - to.w));
}

bool leavesScreen(vec4 from, inout vec4 to)
{
    vec2 path = to.xy - from.xy;
    path = mix(path, vec2(1e-6), lessThan(abs(path), vec2(1e-6)));

    vec2 limit = (step(vec2(0.0), path) - from.xy) / path;
    float share = min(limit.x, limit.y);

    if(share >= 1.0)
        return false;

    to = mix(from, to, max(share, 0.0));
    return true;
}

float findSlope(Background background, vec2 uv, vec2 pixel, float seen)
{
    float next = loadCloseness(background, uv + pixel);
    float afterNext = loadCloseness(background, uv + 2.0 * pixel);

    return min(min(abs(next - seen), abs(afterNext - next)), 0.5 * abs(afterNext - seen));
}

bool isTouching(Background background, vec4 free, vec4 behind)
{
    vec2 path = behind.xy - free.xy;
    vec2 pixel = path / max(length(path * getSize(background)), 1e-4);
    float freeSeen = loadCloseness(background, free.xy);
    float behindSeen = loadCloseness(background, behind.xy);
    float slope = findSlope(background, free.xy, -pixel, freeSeen) + findSlope(background, behind.xy, pixel, behindSeen);
    float jump = max(free.z - freeSeen, 0.0) + behindSeen - behind.z;

    return jump <= 2.0 * (abs(free.z - behind.z) + slope) + behindSeen * k_touching;
}

vec4 findEdge(Background background, vec4 covered, vec4 clear, float cover)
{
    for(uint i = 0u; i < k_refineSteps; ++i)
    {
        vec4 middle = 0.5 * (covered + clear);

        if(loadCloseness(background, middle.xy) < cover)
            clear = middle;
        else
            covered = middle;
    }

    return clear;
}

void searchAlong(Background background, vec4 from, vec4 to, uint steps, inout Search search)
{
    vec4 previous = from;

    for(uint i = 1u; i <= steps; ++i)
    {
        vec4 here = mix(from, to, float(i) / float(steps));
        float seen = loadCloseness(background, here.xy);

        if(seen > search.front)
        {
            search.covered = true;
            continue;
        }

        if(seen <= here.z)
        {
            search.covered = false;
            search.hidden = false;
            search.nearestShown = search.front;
            search.lastFree = here.xy;
            previous = here;
            continue;
        }

        if(search.hidden)
        {
            if(seen < search.cover * k_sameSurface)
            {
                search.found = true;
                search.nearestShown = search.cover * k_sameSurface;
                search.hit = findEdge(background, previous, here, search.nearestShown);
                return;
            }

            search.cover = seen;
            previous = here;
            continue;
        }

        vec4 behind = here;

        for(uint j = 0u; j < k_refineSteps; ++j)
        {
            vec4 middle = 0.5 * (previous + behind);
            float middleSeen = loadCloseness(background, middle.xy);

            if(middleSeen > search.front)
                break;

            if(middleSeen > middle.z)
                behind = middle;
            else
                previous = middle;
        }

        if(search.covered || isTouching(background, previous, behind))
        {
            search.found = true;
            search.hit = behind;
            return;
        }

        search.hidden = true;
        search.cover = seen;
        search.nearestShown = seen * k_sameSurface;
        search.lastFree = previous.xy;
        previous = here;
    }
}

vec3 blendPicture(Background background, vec2 uv, float size, float front)
{
    if(size <= 1.5)
    {
        vec4 depths = textureGather(sampler2D(textures[background.surfaces], samplers[k_samplerNearestClamp]), uv, 0);
        bool isClear = all(lessThanEqual(toCloseness(background, depths), vec4(front)));
        return isClear ? textureLod(sampler2D(textures[background.picture], samplers[k_samplerLinearClamp]), uv, 0.0).rgb : loadPicture(background, uv);
    }

    vec2 texel = 1.0 / getSize(background);
    vec3 sum = vec3(0.0);
    float total = 0.0;

    for(uint i = 0u; i < k_blendTaps; ++i)
    {
        float angle = float(i) * 2.39996323;
        float radius = 0.5 * min(size, k_largestBlend) * sqrt((float(i) + 0.5) / float(k_blendTaps));
        vec2 tap = uv + vec2(cos(angle), sin(angle)) * radius * texel;

        if(loadCloseness(background, tap) > front)
            continue;

        sum += loadPicture(background, tap);
        total += 1.0;
    }

    return total > 0.0 ? sum / total : loadPicture(background, uv);
}

BentBackground findBentBackground(Background background, mat4 viewProjection, BentRay ray, float bendPerPixel)
{
    vec4 entryClip = viewProjection * vec4(ray.entry, 1.0);
    vec4 exitClip = viewProjection * vec4(ray.exit, 1.0);
    vec4 directionClip = viewProjection * vec4(ray.direction, 0.0);
    vec4 reachedClip = stayInFront(entryClip, exitClip);

    vec4 start = toScreen(entryClip, 0.0);
    vec4 end = toScreen(reachedClip, 1.0);
    Search search = Search(start.z * k_inFront, false, false, false, 0.0, start.z * k_inFront, vec4(0.0), start.xy);

    vec4 from = start;
    bool leaves = leavesScreen(from, end);
    searchAlong(background, from, end, k_insideSteps, search);

    float insideShare = search.found ? search.hit.w / (search.hit.z * reachedClip.w) : 1.0;

    if(!search.found && !leaves && reachedClip == exitClip)
    {
        from = end;
        end = directionClip.w > 1e-3 ? vec4(directionClip.xy / directionClip.w * 0.5 + 0.5, 0.0, 1.0) : toScreen(stayInFront(exitClip, exitClip + directionClip * 1000.0), 1.0);
        leaves = leavesScreen(from, end);
        searchAlong(background, from, end, k_outsideSteps, search);
    }

    vec2 uv = search.found ? search.hit.xy : search.lastFree;
    float seen = loadCloseness(background, uv);
    float share = 1.0;

    if(!search.found && !search.hidden && leaves)
    {
        float missing = max(end.z - seen, 0.0) / max(from.z - end.z, 1e-6) * distance(from.xy, end.xy);
        share = exp(-k_edgeFade * missing);
    }

    float pixelsPerRadian = 0.5 * getSize(background).y * length(vec3(viewProjection[0][1], viewProjection[1][1], viewProjection[2][1]));
    float size = 1.0 + bendPerPixel * pixelsPerRadian * clamp(1.0 - seen / start.z, 0.0, 1.0);

    float reach = min(size, k_largestBlend) / max(length((uv - start.xy) * getSize(background)), 1.0);
    float front = min(search.nearestShown, seen * (1.0 + k_touching) + reach * max(start.z - seen, 0.0));

    return BentBackground(blendPicture(background, uv, size, front), share, insideShare);
}

#endif
