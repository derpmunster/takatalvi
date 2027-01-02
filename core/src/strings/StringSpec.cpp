#include "StringSpec.h"

namespace tkt {

static const StringSpec guitar[] = { { 25, 26.8e-5, true, 0 }, { 30, 16.3e-5, true, 0.3 }, { 35, 10.5e-5, true, 0.5 },
                                     { 40, 7.5e-5, true, 2 }, { 45, 5.0e-5, true, 1.3 }, { 50, 3.4e-5, true, 0.8 },
                                     { 55, 6.6e-5, false, 3 }, { 59, 2.4e-5, false, 2.6 }, { 64, 0.7e-5, false, 2.2 } };
static const StringSpec six[] = { { 37, 13.6e-5, true, 0.5 }, { 42, 9.8e-5, true, 1.2 }, { 47, 6.5e-5, true, 1.9 },
                                   { 52, 24.1e-5, false, 3.1 }, { 56, 9.7e-5, false, 2.7 }, { 61, 3.1e-5, false, 1.2 } };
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

static InstrumentSpec with (InstrumentSpec s, double place, double coils, double coilHz, double coilQ, double cableHz)
{
    s.pickupPlace = place;
    s.pickupCoils = coils;
    s.coilHz = coilHz;
    s.coilQ = coilQ;
    s.cableHz = cableHz;
    s.loose = kSoft;
    return s;
}

// Two fat coils a little further from the bridge, with more wire on them: lower, rounder, and heavier on the cable.
const InstrumentSpec kThickHumbucker = with (kTightHumbucker, 0.074, 0.034, 1900, 1.15, 1450);
// One narrow coil half way to the neck, with little wire: it rings high up and the cable takes little.
const InstrumentSpec kClearPickup = with (kTightHumbucker, 0.135, 0.004, 4200, 1.6, 5000);

// A six-string with a short neck and two humbuckers of the old kind: less wire than the nine-string's, so they are open at
// the top, and a little nearer to the strings' middle because the neck is shorter. From its measures only, no recording.
static InstrumentSpec sixString (double place, double coils, double coilHz, double coilQ, double cableHz)
{
    auto s = with (kTightHumbucker, place, coils, coilHz, coilQ, cableHz);
    s.tuning = Tuning::guitarSix();
    s.strings = six;
    s.count = 6;
    return s;
}
const InstrumentSpec kSixBridge = sixString (0.062, 0.0286, 3000, 1.25, 2300);
const InstrumentSpec kSixNeck = sixString (0.245, 0.0286, 2700, 1.1, 2100);
const InstrumentSpec kSixSplit = sixString (0.048, 0.004, 4600, 1.7, 4600); // one coil, and half the wire

// The same bass under another hand. Fingers: fitted to a recorded one, docs/LICENSES.md. Slap: no recording, only physics.
static InstrumentSpec fingers()
{
    auto s = kPickBass;
    s.hand = Hand::Finger;
    s.pickNear = 0.12;
    s.pickSpan = 0.22;
    s.pickHz = 330;
    s.pickSlope = 0.8;
    s.click = 0.03;
    s.thud = 0.14;
    s.winding = 0;
    s.hold = 0.004;
    s.loose = 0.0005;
    s.tap = 0.35;
    return s;
}

static InstrumentSpec thumb()
{
    auto s = kPickBass;
    s.hand = Hand::Slap;
    s.pickNear = 0.22; // over the last frets
    s.pickSpan = 0.14;
    s.pickHz = 700;
    s.pickSlope = 0.75;
    s.click = 0.04;
    s.thud = 0.3;
    s.slap = 0.5;
    s.winding = 0;
    s.hammer = 0.05;
    s.loose = kSoft;
    s.tap = 0.7;
    return s;
}

const InstrumentSpec kFingerBass = fingers(), kSlapBass = thumb();

} // namespace tkt
