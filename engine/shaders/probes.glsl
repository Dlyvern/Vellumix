#ifndef VLX_PROBES_GLSL
#define VLX_PROBES_GLSL

#include "bindless.glsl"
#include "constants.glsl"
#include "octahedral.glsl"
#include "probe_data.glsl"

const float k_probeNormalBias = 0.2;
const float k_probeViewBias = 0.2;
const float k_probeMinVisibility = 0.005;
const float k_probeWeakWeight = 0.2;
const float k_probeBehindWeight = 0.0001;
const float k_probeBehindSide = -0.2;
const float k_probeFrontSide = 0.05;
const float k_probeFadeCells = 4.0;
const float k_probeFullShare = 0.999;
const float k_probeSharpRoughness = 0.3;
const float k_probeRoughRoughness = 0.9;
const uint k_probeAirSteps = 4u;

struct ProbeLight
{
    vec3 irradiance;
    float skyVisibility;
    vec3 sharpReflection;
    float coverage;
    vec3 roughReflection;
    float share;
};

struct ProbeCell
{
    ivec3 base;
    vec3 fraction;
    vec3 position;
    float coverage;
};

struct ProbeCorner
{
    uint probe;
    vec2 tile;
    vec3 position;
    float share;
    float visibility;
};

uint probeIndex(ProbeGrid grid, ivec3 offset)
{
    ivec3 slot = grid.firstSlot + offset;
    slot -= grid.count * ivec3(greaterThanEqual(slot, grid.count));

    return grid.firstProbe + uint(slot.x + grid.count.x * (slot.y + grid.count.y * slot.z));
}

vec2 probeTile(ProbeData probes, uint probe)
{
    uint row = probe >> probes.columnBits;
    return vec2(probe - (row << probes.columnBits), row);
}

vec4 sampleProbeTile(uint texture, vec2 tile, vec3 direction, float size, vec2 texel)
{
    vec2 uv = (tile * (size + 2.0) + 1.0 + octahedralEncode(direction) * size) * texel;

    return textureLod(sampler2D(textures[texture], samplers[k_samplerLinearClamp]), uv, 0.0);
}

vec3 sampleProbeIrradiance(ProbeData probes, vec2 tile, vec3 direction)
{
    return sampleProbeTile(probes.irradianceTexture, tile, direction, k_probeIrradianceSize, probes.irradianceTexel).rgb * k_pi;
}

float sampleProbeSky(ProbeData probes, vec2 tile, vec3 direction)
{
    return sampleProbeTile(probes.skyVisibilityTexture, tile, direction, k_probeIrradianceSize, probes.irradianceTexel).r;
}

vec4 sampleProbeReflection(ProbeData probes, vec2 tile, vec3 direction)
{
    vec3 radiance = sampleProbeTile(probes.reflectionTexture, tile, direction, k_probeReflectionSize, probes.reflectionTexel).rgb;
    float sky = sampleProbeTile(probes.reflectionSkyTexture, tile, direction, k_probeReflectionSize, probes.reflectionTexel).r;

    return vec4(radiance, sky);
}

vec2 sampleProbeDistance(ProbeData probes, vec2 tile, vec3 direction)
{
    return sampleProbeTile(probes.distanceTexture, tile, direction, k_probeDistanceSize, probes.distanceTexel).rg;
}

float probeVisibility(vec2 moments, float reach)
{
    if(reach <= moments.x)
        return 1.0;

    float variance = abs(moments.y - moments.x * moments.x);
    float excess = reach - moments.x;
    float visibility = variance / (variance + excess * excess);
    float cubed = visibility * visibility * visibility;

    return cubed * cubed;
}

float probeWeight(float weight)
{
    if(weight >= k_probeWeakWeight)
        return weight;

    return weight * weight * weight / (k_probeWeakWeight * k_probeWeakWeight);
}

ProbeCell findProbeCell(ProbeGrid grid, vec3 position)
{
    vec3 cells = position / grid.spacing - vec3(grid.firstCell);
    vec3 inside = clamp(cells, vec3(0.0), vec3(grid.count - 1));

    ProbeCell cell;
    cell.base = min(ivec3(inside), grid.count - 2);
    cell.fraction = inside - vec3(cell.base);
    cell.position = (vec3(grid.firstCell) + inside) * grid.spacing;
    cell.coverage = clamp(1.0 - length(cells - inside) / k_probeFadeCells, 0.0, 1.0);
    return cell;
}

ProbeCorner loadProbeCorner(ProbeData probes, ProbeGrid grid, ProbeCell cell, uint index)
{
    ivec3 corner = ivec3(index & 1u, (index >> 1u) & 1u, (index >> 2u) & 1u);
    vec3 axis = mix(1.0 - cell.fraction, cell.fraction, vec3(corner));

    ProbeCorner probe;
    probe.probe = probeIndex(grid, cell.base + corner);

    ProbePlace place = loadProbePlace(probes, probe.probe);

    probe.tile = probeTile(probes, probe.probe);
    probe.position = (vec3(grid.firstCell + cell.base + corner) + place.offset) * grid.spacing;
    probe.share = axis.x * axis.y * axis.z * place.fade;
    probe.visibility = 0.0;

    if(probe.share <= 0.0)
        return probe;

    vec3 fromProbe = cell.position - probe.position;
    float reach = length(fromProbe);
    vec2 moments = sampleProbeDistance(probes, probe.tile, fromProbe / max(reach, 1e-4));

    if(moments.x > 0.0)
        probe.visibility = mix(1.0, max(probeVisibility(moments, reach), k_probeMinVisibility), probes.leakProtection);

    return probe;
}

float probeGridReady(ProbeData probes, uint index, float ready, float total)
{
    bool isBlind = total <= 0.0 && index + 1u < probes.gridCount;
    return isBlind ? 0.0 : min(ready, 1.0);
}

ProbeLight sampleProbeGrid(ProbeData probes, uint index, vec3 position, vec3 geometricNormal, vec3 view, vec3 normal, vec3 reflection, bool withReflection)
{
    ProbeLight result = ProbeLight(vec3(0.0), 0.0, vec3(0.0), 0.0, vec3(0.0), 0.0);
    bool hasReflections = probes.reflectionTexture != k_noTexture;
    ProbeGrid grid = probes.grids[index];
    ProbeCell cell = findProbeCell(grid, position + (geometricNormal * k_probeNormalBias + view * k_probeViewBias) * grid.spacing);

    if(cell.coverage <= 0.0)
        return result;

    float ready = 0.0;
    float total = 0.0;

    for(uint i = 0u; i < 8u; ++i)
    {
        ProbeCorner probe = loadProbeCorner(probes, grid, cell, i);
        ready += probe.share;

        if(probe.visibility <= 0.0)
            continue;

        vec3 toProbe = probe.position - position;
        float side = dot(toProbe / max(length(toProbe), 1e-4), geometricNormal);
        float facing = side * 0.5 + 0.5;
        float inFront = mix(k_probeBehindWeight, 1.0, smoothstep(k_probeBehindSide, k_probeFrontSide, side));
        float weight = probeWeight((facing * facing + 0.2) * probe.visibility) * probe.share * inFront;

        result.irradiance += sampleProbeIrradiance(probes, probe.tile, normal) * weight;
        total += weight;

        if(!withReflection)
            continue;

        if(!hasReflections)
        {
            result.skyVisibility += sampleProbeSky(probes, probe.tile, reflection) * weight;
            continue;
        }

        vec4 reflected = sampleProbeReflection(probes, probe.tile, reflection);

        result.sharpReflection += reflected.rgb * weight;
        result.skyVisibility += reflected.a * weight;
        result.roughReflection += sampleProbeIrradiance(probes, probe.tile, reflection) / k_pi * weight;
    }

    result.coverage = cell.coverage;
    result.share = cell.coverage * probeGridReady(probes, index, ready, total);

    float scale = total > 0.0 ? result.share / total : 0.0;

    result.irradiance *= scale;
    result.skyVisibility *= scale;
    result.sharpReflection *= scale;
    result.roughReflection *= scale;
    return result;
}

ProbeLight sampleProbes(ProbeData probes, vec3 position, vec3 geometricNormal, vec3 view, vec3 normal, vec3 reflection, bool withReflection)
{
    ProbeLight result = sampleProbeGrid(probes, 0u, position, geometricNormal, view, normal, reflection, withReflection);

    for(uint i = 1u; i < probes.gridCount && result.share < k_probeFullShare; ++i)
    {
        ProbeLight wider = sampleProbeGrid(probes, i, position, geometricNormal, view, normal, reflection, withReflection);
        float missing = 1.0 - result.share;

        result.irradiance += wider.irradiance * missing;
        result.skyVisibility += wider.skyVisibility * missing;
        result.sharpReflection += wider.sharpReflection * missing;
        result.roughReflection += wider.roughReflection * missing;
        result.coverage = max(result.coverage, wider.coverage);
        result.share += wider.share * missing;
    }

    return result;
}

vec3 probeReflection(ProbeData probes, ProbeLight light, vec3 sky, float roughness)
{
    vec3 sharp = light.sharpReflection + sky * light.skyVisibility;

    if(probes.reflectionTexture == k_noTexture)
        return sharp;

    return mix(sharp, light.roughReflection, smoothstep(k_probeSharpRoughness, k_probeRoughRoughness, roughness));
}

vec2 probeGridOpenness(ProbeData probes, uint index, vec3 position)
{
    ProbeGrid grid = probes.grids[index];
    ProbeCell cell = findProbeCell(grid, position);

    if(cell.coverage <= 0.0)
        return vec2(0.0);

    float openness = 0.0;
    float ready = 0.0;
    float total = 0.0;

    for(uint i = 0u; i < 8u; ++i)
    {
        ProbeCorner probe = loadProbeCorner(probes, grid, cell, i);
        ready += probe.share;

        if(probe.visibility <= 0.0)
            continue;

        float weight = probeWeight(probe.visibility) * probe.share;

        openness += sampleProbeSky(probes, probe.tile, vec3(0.0, 1.0, 0.0)) * weight;
        total += weight;
    }

    float share = cell.coverage * probeGridReady(probes, index, ready, total);
    return vec2(total > 0.0 ? openness / total * share : 0.0, share);
}

float probeAirOpenness(ProbeData probes, vec3 position)
{
    vec2 result = probeGridOpenness(probes, 0u, position);

    for(uint i = 1u; i < probes.gridCount && result.y < k_probeFullShare; ++i)
        result += probeGridOpenness(probes, i, position) * (1.0 - result.y);

    return result.x + 1.0 - result.y;
}

float probeOpenAirLength(ProbeData probes, vec3 origin, vec3 direction, float range)
{
    ProbeGrid widest = probes.grids[probes.gridCount - 1u];
    vec3 low = vec3(widest.firstCell) * widest.spacing;
    vec3 high = vec3(widest.firstCell + widest.count - 1) * widest.spacing;
    vec3 slope = mix(direction, vec3(1e-6), lessThan(abs(direction), vec3(1e-6)));
    vec3 exits = max((low - origin) / slope, (high - origin) / slope);
    float covered = clamp(min(exits.x, min(exits.y, exits.z)), 0.0, range);

    float openness = 0.0;

    for(uint i = 0u; i < k_probeAirSteps; ++i)
        openness += probeAirOpenness(probes, origin + direction * (covered * (float(i) + 0.5) / float(k_probeAirSteps)));

    return range - covered * (1.0 - openness / float(k_probeAirSteps));
}

#endif
