#version 460

layout(location = 0) out vec4 outColor;

const float k_resolution = 64.0;
const float k_tileSize = 66.0;

vec3 hash(vec3 p)
{
    uvec3 q = uvec3(ivec3(p)) * uvec3(1597334673u, 3812015801u, 2798796415u);
    q = (q.x ^ q.y ^ q.z) * uvec3(1597334673u, 3812015801u, 2798796415u);

    return vec3(q) * (2.0 / 4294967295.0) - 1.0;
}

float gradientNoise(vec3 x, float frequency)
{
    vec3 p = floor(x);
    vec3 w = fract(x);
    vec3 u = w * w * w * (w * (w * 6.0 - 15.0) + 10.0);

    float n000 = dot(hash(mod(p + vec3(0.0, 0.0, 0.0), frequency)), w - vec3(0.0, 0.0, 0.0));
    float n100 = dot(hash(mod(p + vec3(1.0, 0.0, 0.0), frequency)), w - vec3(1.0, 0.0, 0.0));
    float n010 = dot(hash(mod(p + vec3(0.0, 1.0, 0.0), frequency)), w - vec3(0.0, 1.0, 0.0));
    float n110 = dot(hash(mod(p + vec3(1.0, 1.0, 0.0), frequency)), w - vec3(1.0, 1.0, 0.0));
    float n001 = dot(hash(mod(p + vec3(0.0, 0.0, 1.0), frequency)), w - vec3(0.0, 0.0, 1.0));
    float n101 = dot(hash(mod(p + vec3(1.0, 0.0, 1.0), frequency)), w - vec3(1.0, 0.0, 1.0));
    float n011 = dot(hash(mod(p + vec3(0.0, 1.0, 1.0), frequency)), w - vec3(0.0, 1.0, 1.0));
    float n111 = dot(hash(mod(p + vec3(1.0, 1.0, 1.0), frequency)), w - vec3(1.0, 1.0, 1.0));

    return mix(mix(mix(n000, n100, u.x), mix(n010, n110, u.x), u.y), mix(mix(n001, n101, u.x), mix(n011, n111, u.x), u.y), u.z);
}

float worleyNoise(vec3 x, float frequency)
{
    vec3 cell = floor(x);
    vec3 p = fract(x);
    float nearest = 10.0;

    for(int i = -1; i <= 1; ++i)
    {
        for(int j = -1; j <= 1; ++j)
        {
            for(int k = -1; k <= 1; ++k)
            {
                vec3 offset = vec3(i, j, k);
                vec3 point = hash(mod(cell + offset + frequency, frequency)) * 0.5 + 0.5 + offset;
                vec3 d = p - point;
                nearest = min(nearest, dot(d, d));
            }
        }
    }

    return 1.0 - nearest;
}

float perlinFbm(vec3 p, float frequency, int octaves)
{
    float amplitude = 1.0;
    float sum = 0.0;

    for(int i = 0; i < octaves; ++i)
    {
        sum += amplitude * gradientNoise(p * frequency, frequency);
        frequency *= 2.0;
        amplitude *= 0.55;
    }

    return sum;
}

float worleyFbm(vec3 p, float frequency)
{
    return worleyNoise(p * frequency, frequency) * 0.625 + worleyNoise(p * frequency * 2.0, frequency * 2.0) * 0.25 + worleyNoise(p * frequency * 4.0, frequency * 4.0) * 0.125;
}

float remap(float value, float low, float high, float newLow, float newHigh)
{
    return newLow + (value - low) / (high - low) * (newHigh - newLow);
}

void main()
{
    vec2 tile = floor(gl_FragCoord.xy / k_tileSize);
    vec2 local = mod(gl_FragCoord.xy - tile * k_tileSize - 1.0 + k_resolution, k_resolution);
    float slice = tile.y * 8.0 + tile.x;
    vec3 p = vec3(local, slice + 0.5) / k_resolution;

    float billow = abs(mix(1.0, perlinFbm(p, 4.0, 4), 0.5) * 2.0 - 1.0);
    float worleyLow = worleyFbm(p, 4.0);
    float worleyMid = worleyFbm(p, 8.0);
    float worleyHigh = worleyNoise(p * 16.0, 16.0) * 0.6 + worleyNoise(p * 32.0, 32.0) * 0.4;

    float perlinWorley = remap(billow, 0.0, 1.0, worleyLow, 1.0);
    float erosion = worleyLow * 0.625 + worleyMid * 0.25 + worleyHigh * 0.125;
    float shape = clamp(remap(remap(perlinWorley, erosion - 1.0, 1.0, 0.0, 1.0), 0.62, 0.96, 0.0, 1.0), 0.0, 1.0);

    float detail = clamp(remap(worleyMid * 0.6 + worleyHigh * 0.4, 0.45, 0.9, 0.0, 1.0), 0.0, 1.0);
    float weather = clamp(perlinFbm(p, 2.0, 4) * 0.75 + 0.5, 0.0, 1.0);
    float variation = clamp(perlinFbm(p + vec3(0.37, 0.61, 0.19), 3.0, 4) * 0.75 + 0.5, 0.0, 1.0);

    outColor = vec4(shape, detail, weather, variation);
}
