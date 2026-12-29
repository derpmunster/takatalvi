#pragma once
#include <tkt/Tuning.h>

namespace tkt {

/** One string as it is strung, at the pitch it was chosen for. tools/bench/physics.py works these
    out: 28 inch guitar, 35 inch bass. B is good to a factor of about 1.5. */
struct StringSpec
{
    int midi;           ///< the pitch the gauge was chosen for; slackened, B rises with 1 / f^2
    double stiffness;   ///< B in f_n = n f sqrt ((1 + B n^2) / (1 + B t^2)), open; t is InstrumentSpec::tunedOn
    bool wound;
    double trimDb;      ///< evens out the strings over the first half second of an open note
};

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
};

extern const InstrumentSpec kTightHumbucker, kPickBass;

} // namespace tkt
