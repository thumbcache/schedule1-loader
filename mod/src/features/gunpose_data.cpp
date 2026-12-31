#include "gunpose_data.hpp"
#include <algorithm>

namespace gunpose {
const Grip grips[3] = {
    {{{0.0021261f, -0.0046841f, -0.032942f}, {0.45299f, -0.43152f, -0.53748f, 0.56542f}}, {{-0.012404f, -0.016881f, -0.031669f}, {0.4728f, 0.69159f, 0.34455f, 0.42362f}},
     {{-0.45589f, -0.13302f, -0.31208f, -0.82285f}, {-0.0481f, 0.012398f, 0.49065f, -0.86994f}, {-0.045869f, 0.014437f, 0.32665f, -0.94392f}, {-0.32952f, -0.070146f, 0.090396f, -0.93719f}, {-0.73659f, -0.013356f, -0.080476f, -0.67141f}, {-0.4086f, -0.019384f, -0.056587f, -0.91075f}},
     {{0.18931f, -0.02707f, -0.2079f, 0.95927f}, {0.0045486f, 0.02086f, 0.019147f, 0.99959f}, {0.0050658f, 0.018844f, 0.00029099f, 0.99981f}, {-0.10479f, -0.0016655f, 0.0088627f, 0.99445f}, {0.44947f, -0.0049151f, -0.021847f, 0.89302f}, {0.059229f, -0.0062854f, -0.00098939f, 0.99822f}},
     {0.25325f, 0.207f, 0.207f}, {0, 0, -0.0588f}, {0, -0.045f, -0.0775f}, {}, 0},
    {{{0.0033971f, -0.0032284f, -0.03174f}, {0.49628f, -0.42875f, -0.52474f, 0.54271f}}, {{-0.0114f, -0.015877f, -0.032303f}, {0.46206f, 0.67138f, 0.38932f, 0.42917f}},
     {{-0.45589f, -0.13302f, -0.31208f, -0.82285f}, {-0.0481f, 0.012398f, 0.49065f, -0.86994f}, {-0.045869f, 0.014437f, 0.32665f, -0.94392f}, {-0.32952f, -0.070146f, 0.090396f, -0.93719f}, {-0.73659f, -0.013356f, -0.080476f, -0.67141f}, {-0.4086f, -0.019384f, -0.056587f, -0.91075f}},
     {{0.18931f, -0.02707f, -0.2079f, 0.95927f}, {0.0045486f, 0.02086f, 0.019147f, 0.99959f}, {0.0050658f, 0.018844f, 0.00029099f, 0.99981f}, {-0.10479f, -0.0016655f, 0.0088627f, 0.99445f}, {0.44947f, -0.0049151f, -0.021847f, 0.89302f}, {0.059229f, -0.0062854f, -0.00098939f, 0.99822f}},
     {0.233f, 0.19075f, 0.19075f}, {0, 0, -0.0678f}, {0, -0.045f, -0.0928f}, {}, 0},
    {{{0.0031734f, 0.0024869f, -0.063907f}, {0.61178f, -0.32177f, -0.60072f, 0.40166f}}, {{-0.0059585f, -0.0040526f, 0.020992f}, {0.55965f, 0.49493f, 0.60391f, 0.27771f}},
     {{-0.25444f, -0.036411f, -0.41166f, -0.87434f}, {-0.035281f, 0.015032f, 0.37524f, -0.92613f}, {-0.021245f, 0.016916f, 0.087059f, -0.99583f}, {-0.0089748f, 0.025004f, -0.11519f, -0.99299f}, {-0.17135f, -0.014116f, -0.010472f, -0.98505f}, {-0.082591f, -0.015361f, -0.018789f, -0.99629f}},
     {{0.04233f, 0.051516f, -0.366f, 0.92822f}, {0.012527f, 0.018739f, 0.21542f, 0.97626f}, {0.0089381f, 0.018802f, 0.10258f, 0.99451f}, {0.72645f, -0.060374f, 0.021507f, 0.68422f}, {0.44481f, -0.0049466f, -0.021441f, 0.89536f}, {0.60099f, -0.01616f, -0.044619f, 0.79784f}},
     {0.175f, 0.175f, 0.175f}, {0, 0.003f, -0.23f}, {0, -0.0114f, -0.27f}, {0, -0.022f, 0.165f}, 0.0423f},
};

const Q restForeRight{-0.0108f, 0.1271f, 0.697f, 0.7057f}, restForeLeft{-0.0092f, -0.2457f, -0.7057f, 0.6645f};

const Stance stances[3] = {
    {{0.025f, -0.035f, 0.083f}, -3, {-0.004f, -0.008f, -0.006f}, {16, -14, 6}, {-0.012f, 0.014f, -0.002f}, {-22, -18, -16},
     {0.052f, -0.074f, -0.004f}, {-0.040f, -0.084f, 0.004f}, {0.050f, -0.074f, -0.002f}, {-0.046f, -0.080f, 0.0f}},
    {{0.031f, -0.040f, 0.066f}, -4, {-0.003f, -0.004f, 0.002f}, {12, -26, 10}, {-0.009f, 0.008f, 0.005f}, {-12, -20, -22},
     {0.062f, -0.066f, -0.050f}, {-0.040f, -0.084f, 0.010f}, {0.056f, -0.072f, -0.050f}, {-0.046f, -0.080f, 0.010f}},
    {{0.028f, -0.038f, 0.080f}, -3, {-0.004f, -0.006f, 0}, {14, -20, 8}, {-0.011f, 0.011f, 0.003f}, {-14, -22, -18},
     {0.054f, -0.074f, -0.016f}, {-0.040f, -0.084f, 0.008f}, {0.050f, -0.076f, -0.010f}, {-0.046f, -0.080f, 0.006f}},
};

const Hold holds[] = {
    {.id = "m1911", .style = PistolGrip, .stance = Handgun, .work = SlideOver, .gripTop = {0, 0, -0.0588f}, .gripLow = {0, -0.045f, -0.0775f}, .sight = 0.0688f, .sightRear = -0.068f, .rear = -0.109f, .magazine = true, .magTop = {0, 0.02f, -0.052f}, .magLow = {0, -0.07f, -0.1115f}, .handle = {0, 0.064f, -0.066f}, .travel = 0.041f},
    {.id = "goldenm1911", .style = PistolGrip, .stance = Handgun, .work = SlideOver, .gripTop = {0, 0, -0.0588f}, .gripLow = {0, -0.045f, -0.0775f}, .sight = 0.0688f, .sightRear = -0.068f, .rear = -0.109f, .magazine = true, .magTop = {0, 0.02f, -0.052f}, .magLow = {0, -0.07f, -0.1115f}, .handle = {0, 0.064f, -0.066f}, .travel = 0.041f},
    {.id = "revolver", .style = RevolverGrip, .stance = Handgun, .feed = Cylinder, .gripTop = {0, 0, -0.0678f}, .gripLow = {0, -0.045f, -0.0928f}, .sight = 0.0735f, .sightRear = -0.04f, .rear = -0.116f},
    {.id = "pumpshotgun", .style = PistolGrip, .stance = Long, .feed = Shells, .work = PumpSlide, .gripTop = {0, 0.003f, -0.23f}, .gripLow = {0, -0.0114f, -0.27f}, .handShift = {0.0005f, -0.004f, -0.009f}, .handTilt = -30, .sight = 0.047f, .sightRear = -0.07f, .rear = -0.355f, .under = true, .support = {0, -0.022f, 0.165f}, .supportWide = 0.0423f, .port = {0, -0.012f, -0.115f}},
    {.id = "leet_smg", .style = PistolGrip, .stance = Short, .work = SlideOver, .gripTop = {0, 0, -0.0585f}, .gripLow = {0, -0.05f, -0.0698f}, .sight = 0.09f, .sightRear = -0.04f, .rear = -0.099f, .magazine = true, .magTop = {0, 0.05f, 0.041f}, .magLow = {0, -0.086f, 0.064f}, .handle = {0, 0.086f, 0.055f}, .travel = 0.03f},
    {.id = "leet_heavy_pistol", .style = PistolGrip, .stance = Handgun, .work = SlideOver, .gripTop = {0, 0, -0.0714f}, .gripLow = {0, -0.045f, -0.0817f}, .sight = 0.063f, .sightRear = -0.081f, .rear = -0.121f, .magazine = true, .magTop = {0, 0.02f, -0.06f}, .magLow = {0, -0.066f, -0.098f}, .handle = {0, 0.058f, -0.088f}, .travel = 0.041f, .sealed = true},
    {.id = "leet_compact", .style = PistolGrip, .stance = Handgun, .work = SlideOver, .gripTop = {0, 0, -0.0732f}, .gripLow = {0, -0.04f, -0.0859f}, .sight = 0.0665f, .sightRear = -0.086f, .rear = -0.111f, .magazine = true, .magTop = {0, 0.027f, -0.06f}, .magLow = {0, -0.0615f, -0.096f}, .handle = {0, 0.056f, -0.075f}, .travel = 0.041f},
    {.id = "leet_snub", .style = RevolverGrip, .stance = Handgun, .feed = Cylinder, .gripTop = {0, 0, -0.0655f}, .gripLow = {0, -0.04f, -0.0842f}, .sight = 0.0757f, .sightRear = -0.04f, .rear = -0.113f},
    {.id = "leet_bullpup", .style = PistolGrip, .stance = Short, .work = SlideSide, .gripTop = {0, 0, -0.059f}, .gripLow = {0, -0.05f, -0.0906f}, .handShift = {0.001f, -0.0025f, -0.002f}, .handTilt = 0, .sight = 0.0982f, .sightRear = -0.12f, .rear = -0.368f, .under = true, .support = {0, 0.0271f, 0.05f}, .supportWide = 0.036f, .magazine = true, .magTop = {0, 0.045f, -0.15f}, .magLow = {-0.006f, -0.18f, -0.156f}, .handle = {-0.0156f, 0.062f, -0.19f}, .travel = 0.03f},
    {.id = "leet_rifle", .style = PistolGrip, .stance = Long, .work = BoltRight, .gripTop = {0, -0.02f, -0.176f}, .gripLow = {0, -0.07f, -0.198f}, .handShift = {0.001f, -0.007f, -0.002f}, .handTilt = -4, .sight = 0.055f, .sightRear = -0.034f, .rear = -0.476f, .under = true, .support = {0, -0.0197f, 0.1f}, .supportWide = 0.041f, .magazine = true, .magTop = {0, -0.027f, -0.101f}, .magLow = {0, -0.199f, -0.068f}, .handle = {0.0351f, 0.0181f, -0.0724f}},
    {.id = "leet_carbine", .style = PistolGrip, .stance = Long, .work = BoltRight, .gripTop = {0, -0.03f, -0.2164f}, .gripLow = {0, -0.09f, -0.2358f}, .sight = 0.073f, .sightRear = -0.145f, .rear = -0.463f, .under = true, .support = {0, -0.0004f, 0.15f}, .supportWide = 0.041f, .magazine = true, .magTop = {0, -0.025f, -0.075f}, .magLow = {0, -0.182f, -0.073f}, .handle = {0.0112f, 0.0209f, -0.075f}},
    {.id = "leet_lmg", .style = PistolGrip, .stance = Long, .work = BoltRight, .gripTop = {0, -0.04f, -0.2199f}, .gripLow = {0, -0.09f, -0.2367f}, .handShift = {0.001f, -0.0025f, 0}, .sight = 0.08f, .sightRear = -0.161f, .rear = -0.488f, .under = true, .support = {0, -0.0384f, 0.15f}, .supportWide = 0.047f, .magazine = true, .magTop = {0, -0.03f, -0.042f}, .magLow = {-0.014f, -0.158f, -0.042f}, .handle = {0.0471f, 0.012f, -0.021f}},
    {.id = "leet_sniper", .style = PistolGrip, .stance = Long, .work = BoltRight, .gripTop = {0, -0.04f, -0.2214f}, .gripLow = {0, -0.09f, -0.2366f}, .handShift = {0, -0.0025f, -0.002f}, .handTilt = -8, .sight = 0.08f, .sightRear = -0.229f, .rear = -0.497f, .under = true, .support = {0, -0.0223f, 0.14f}, .supportWide = 0.044f, .magazine = true, .magTop = {0, -0.006f, -0.092f}, .magLow = {0, -0.083f, -0.089f}, .handle = {0.0583f, -0.0261f, -0.2009f}, .cycle = 1.4f},
    {.id = "leet_tactical", .style = PistolGrip, .stance = Long, .feed = Shells, .work = PumpSlide, .gripTop = {0, -0.03f, -0.2193f}, .gripLow = {0, -0.085f, -0.2452f}, .handShift = {0, -0.0025f, -0.002f}, .handTilt = -8, .sight = 0.0644f, .sightRear = -0.199f, .rear = -0.498f, .under = true, .support = {0, -0.018f, 0.165f}, .supportWide = 0.04f, .port = {0, -0.02f, -0.14f}, .cycle = 0.8f},
    {.id = "leet_marksman", .style = PistolGrip, .stance = Long, .work = BoltRight, .gripTop = {0, -0.011f, -0.23f}, .gripLow = {0, -0.028f, -0.27f}, .handShift = {0.0005f, 0, -0.006f}, .handTilt = -50, .sight = 0.0569f, .sightRear = -0.145f, .rear = -0.467f, .under = true, .support = {0, -0.0026f, 0.12f}, .supportWide = 0.024f, .magazine = true, .magTop = {0, -0.015f, -0.095f}, .magLow = {0, -0.053f, -0.095f}, .handle = {0.0307f, 0.0061f, -0.1142f}, .cycle = 1.15f},
    {.id = "leet_double", .style = PistolGrip, .stance = Long, .feed = Break, .gripTop = {0, 0.0235f, -0.23f}, .gripLow = {0, -0.0036f, -0.28f}, .handShift = {0.0005f, -0.0045f, -0.01f}, .handTilt = -30, .sight = 0.056f, .sightRear = -0.171f, .rear = -0.361f, .under = true, .support = {0, -0.0002f, 0.06f}, .supportWide = 0.046f, .port = {0, 0.047f, -0.16f}, .hinge = {0, 0.006f, -0.085f}},
    {.id = "leet_lever", .style = PistolGrip, .stance = Long, .feed = Shells, .work = LeverRight, .gripTop = {0, 0.003f, -0.23f}, .gripLow = {0, -0.0032f, -0.29f}, .handShift = {0.0005f, -0.0025f, 0.003f}, .handTilt = -50, .sight = 0.0466f, .sightRear = 0.02f, .rear = -0.55f, .under = true, .support = {0, -0.015f, 0.11f}, .supportWide = 0.036f, .port = {0, -0.008f, -0.09f}, .hinge = {0, -0.014f, -0.127f}, .cycle = 0.85f},
};
const int holdCount = sizeof holds / sizeof *holds;

const Hold* holdOf(const char* id) {
    for (auto& h : holds)
        if (!strcmp(h.id, id)) return &h;
    return nullptr;
}

Hold holdFor(const char* id, Shape shape, float top, float rear) {
    if (const Hold* known = holdOf(id)) return *known;
    Hold h = *holdOf(shape == ShapeLong ? "pumpshotgun" : shape == ShapeRevolver ? "revolver" : "m1911");
    h.known = false;
    if (h.work != PumpSlide) h.work = NoWork;
    if (top > h.gripTop.y + 0.02f && top < 0.16f) h.sight = top;
    if (rear < h.gripTop.z && rear > -0.6f) h.rear = rear;
    h.sightRear = std::max(h.rear * 0.4f, -0.2f);
    return h;
}
}
