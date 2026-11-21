#include "BackgroundCommon.hlsli"

static const int kFamilyCount = 7;
static const int kStrandsPerFamily = 3;
static const float kFullTurn = 6.2831853f;

static const float3 kOrbitNormals[kFamilyCount] =
{
    { 0.20f, 1.00f,  0.25f },
    { 0.90f, 0.42f, -0.20f },
    {-0.65f, 0.74f,  0.46f },
    { 0.12f, 0.62f,  0.90f },
    { 0.61f, 0.65f,  0.70f },
    { 0.75f, 0.32f, -0.72f },
    {-0.41f, 0.77f, -0.83f },
};

static const float3 kThreadColors[kFamilyCount] =
{
    { 0.90f, 0.04f, 0.20f },
    { 0.02f, 0.65f, 0.78f },
    { 0.47f, 0.12f, 0.93f },
    { 0.98f, 0.32f, 0.03f },
    { 0.09f, 0.73f, 0.28f },
    { 0.09f, 0.29f, 0.95f },
    { 0.93f, 0.72f, 0.09f },
};

struct ThreadSample
{
    float depth;
    float coverage;
    float crossSection;
    float fiberPhase;
    int colorIndex;
};

float3 BackgroundRay(float2 fragCoord)
{
    // 背景板は画面を覆うまで拡大されるため、板の UV を実際の視錐台に合わせる。
    float boardAspect = iResolution.x / iResolution.y;
    float boardScale = max(1.0f, iCameraParams.y / boardAspect);
    float2 boardPosition = (2.0f * fragCoord / iResolution - 1.0f) * float2(boardAspect, 1.0f);
    float2 viewOffset = boardPosition * (boardScale * tan(iCameraParams.x * 0.5f));
    return normalize(iCameraForward.xyz + iCameraRight.xyz * viewOffset.x + iCameraUp.xyz * viewOffset.y);
}

float3 ShadeThread(ThreadSample thread)
{
    float crossSection = clamp(thread.crossSection, -1.0f, 1.0f);
    float roundness = sqrt(1.0f - crossSection * crossSection);
    float light = saturate(0.87f * roundness - 0.49f * crossSection);
    float fibers = 0.92f + 0.08f * cos(thread.fiberPhase + crossSection * 5.0f);
    float depthShade = saturate(1.15f - 0.44f * thread.depth);
    float sheen = 0.12f * pow(light, 12.0f);
    return (kThreadColors[thread.colorIndex] * (0.13f + 0.78f * light) * fibers + sheen) * depthShade;
}

void mainImage(out float4 fragColor, in float2 fragCoord)
{
    float3 ray = BackgroundRay(fragCoord);
    ThreadSample front = (ThreadSample)0;
    ThreadSample back = (ThreadSample)0;
    front.depth = 2.0f;
    back.depth = 2.0f;

    [loop]
    for (int familyIndex = 0; familyIndex < kFamilyCount; ++familyIndex)
    {
        float3 axis = normalize(kOrbitNormals[familyIndex]);
        float3 east = normalize(cross(axis, float3(0.0f, 1.0f, 0.0f)));
        float3 north = cross(axis, east);
        float longitude = atan2(dot(ray, north), dot(ray, east));
        float elevation = dot(ray, axis);

        float phase = familyIndex * 1.71f;
        float broadWave = longitude * (3.0f + familyIndex % 3) + phase;
        float fineWave = longitude * 7.0f - phase;
        float center = 0.33f * sin(broadWave) + 0.10f * sin(fineWave);
        float centerSlope = 0.33f * (3.0f + familyIndex % 3) * cos(broadWave) + 0.70f * cos(fineWave);
        float twistRate = 4.0f + familyIndex % 2;
        float baseDepth = 0.90f + 0.030f * familyIndex + 0.13f * sin(2.0f * longitude + phase);

        [unroll]
        for (int strandIndex = 0; strandIndex < kStrandsPerFamily; ++strandIndex)
        {
            // 同じ軌道の紐を互いにずらしてねじり、交差するたびに前後を入れ替える。
            float twist = twistRate * longitude + phase + strandIndex * (kFullTurn / kStrandsPerFamily);
            float twistSin, twistCos;
            sincos(twist, twistSin, twistCos);
            float height = center + 0.18f * twistSin;
            float slope = centerSlope + 0.18f * twistRate * twistCos;

            // 球面上の傾きで補正し、曲線の向きにかかわらず紐の太さを保つ。
            float radiusSquared = 1.0f - height * height;
            float distance = (elevation - height) * rsqrt(radiusSquared + slope * slope / radiusSquared);
            float width = 0.0085f + 0.0013f * ((familyIndex + strandIndex * 2) % 5);
            float edge = clamp(0.5f * fwidth(distance), 0.0001f, 0.5f * width);
            float coverage = 1.0f - smoothstep(width - edge, width + edge, abs(distance));

            if (coverage > 0.0f)
            {
                ThreadSample thread;
                thread.depth = baseDepth + 0.095f * twistCos;
                thread.coverage = coverage;
                thread.crossSection = distance / width;
                thread.fiberPhase = 176.0f * longitude + twist;
                thread.colorIndex = (familyIndex + 3 * strandIndex) % kFamilyCount;

                if (thread.depth < front.depth)
                {
                    back = front;
                    front = thread;
                }
                else if (thread.depth < back.depth)
                {
                    back = thread;
                }
            }
        }
    }

    // 近い紐で奥の紐を隠し、輪郭だけを滑らかに重ねる。紐のない領域は黒になる。
    float3 color = lerp(ShadeThread(back) * back.coverage, ShadeThread(front), front.coverage);
    fragColor = float4(color, 1.0f);
}
