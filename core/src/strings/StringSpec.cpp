#include "StringSpec.h"

namespace tkt {

static const StringSpec guitar[] = { { 25, 26.8e-5, true, 0 }, { 30, 16.3e-5, true, 0.3 }, { 35, 10.5e-5, true, 0.5 },
                                     { 40, 7.5e-5, true, 2 }, { 45, 5.0e-5, true, 1.3 }, { 50, 3.4e-5, true, 0.8 },
                                     { 55, 6.6e-5, false, 3 }, { 59, 2.4e-5, false, 2.6 }, { 64, 0.7e-5, false, 2.2 } };
static const StringSpec bass[] = { { 23, 13.9e-5, true, 0 }, { 28, 7.7e-5, true, 0.4 }, { 33, 4.6e-5, true, 0.8 }, { 38, 2.8e-5, true, 1.3 }, { 43, 2.1e-5, true, 1.8 } };

const InstrumentSpec kTightHumbucker {
    .tuning = Tuning::guitarStandard(), .strings = guitar, .count = 9, .tunedOn = 5.8, .level = 0.095,
    .pickNear = 0.03, .pickSpan = 0.30, .pickHz = 2300, .pickSlope = 0.55,
    .pickupPlace = 0.056, .pickupCoils = 0.025, .coilHz = 2600, .coilQ = 0.9, .cableHz = 1800,
    .fadeLow = 3, .fadeLinear = 18, .fadeSquare = 22, .plainSquare = 0.35,
    .palmPull = 17, .palmPitch = 0.8, .palmMost = 1000, .palmFlesh = 0.2,
    .click = 0.05, .thud = 0.22, .slap = 0.05, .winding = 0.012 };

const InstrumentSpec kPickBass {
    .tuning = Tuning::bassStandard(), .strings = bass, .count = 5, .tunedOn = 4, .level = 0.115,
    .pickNear = 0.07, .pickSpan = 0.30, .pickHz = 400, .pickSlope = 0.55,
    .pickupPlace = 0.090, .pickupCoils = 0.02, .coilHz = 3000, .coilQ = 0.8, .cableHz = 2500,
    .fadeLow = 2.5, .fadeLinear = 18, .fadeSquare = 22, .plainSquare = 1,
    .palmPull = 42, .palmPitch = 0.8, .palmMost = 1000, .palmFlesh = 0.6,
    .click = 0.05, .thud = 0.18, .slap = 0.05, .winding = 0.02 };

} // namespace tkt
