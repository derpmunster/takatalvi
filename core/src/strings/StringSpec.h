#pragma once
#include <tkt/Tuning.h>

namespace tkt {

/** One string as it is strung, at the pitch it was chosen for. tools/bench/physics.py works these
    out: 28 inch guitar, 24.75 inch six-string, 35 inch bass. B is good to a factor of about 1.5. */
struct StringSpec
{
    int midi;           ///< the pitch the gauge was chosen for; slackened, B rises with 1 / f^2
    double stiffness;   ///< B in f_n = n f sqrt ((1 + B n^2) / (1 + B t^2)), open; t is InstrumentSpec::tunedOn
    bool wound;
    double trimDb;      ///< evens out the strings over the first half second of an open note
};

enum class Hand { Pick, Finger, Slap };

/** Places are shares of the open string from the bridge. Fades are in dB a second. */
struct InstrumentSpec
{
    Tuning tuning;
    const StringSpec* strings;
    int count;
    double tunedOn;                     ///< the partial that is exactly in tune. A tuner hears the strong low partials, not the first alone
    double level;                       ///< output of a full-force stroke

    double pickNear, pickSpan;          ///< where the pick lands: near + span * Stroke::position
    double pickHz, pickSlope;           ///< how sharp the pick's edge is
    double pickupPlace, pickupCoils;    ///< centre of the pickup, and how far apart its two coils are
    double coilHz, coilQ;               ///< resonance of the coil and its cable
    double cableHz;                     ///< and what the rest of the way takes off the top

    double fadeLow, fadeLinear, fadeSquare; ///< open: low + linear k + square k^2, k in kHz
    double plainSquare;                 ///< what is left of the last on a string without winding
    double palmPull, palmPitch, palmMost;   ///< the palm on partial n: pull (f1 / 140)^pitch n^2, bent over at most
    double palmFlesh;                   ///< and what the flesh takes off the start

    double click, thud, slap, winding;  ///< contact sounds against the stroke

    Hand hand = Hand::Pick;             ///< what is left out below is the pick's
    double hold = 0, loose = 0;         ///< seconds: how much longer it rests on the string, and how gradually it lets go
    double hammer = 0;                  ///< a blow gives partial n more than a pluck does: sqrt (1 + hammer n^2)
    double tap = 1;                     ///< pitch of the click, against a pick's
};

/** No edge at all is sharper than this. A string that is free from one sample to the next ticks over 10 kHz. */
inline constexpr double kSoft = 0.00006;

/** Every kind of one guitar or bass has the same strings. All guitars are as loud as the first kind. */
extern const InstrumentSpec kTightHumbucker, kThickHumbucker, kClearPickup;
extern const InstrumentSpec kSixBridge, kSixNeck, kSixSplit;
extern const InstrumentSpec kPickBass, kFingerBass, kSlapBass;

} // namespace tkt
