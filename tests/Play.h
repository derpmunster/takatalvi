#pragma once
#include <tkt/Engine.h>
#include <tkt/Rng.h>

/** Throws everything a player and a host can do at an engine, chosen by the generator. */
inline void playRandomly (tkt::Engine& e, tkt::Rng& rng, int blockSize)
{
    const auto offset = [&] { return static_cast<int> (rng.uniform() * static_cast<float> (blockSize)); };
    const int actions = static_cast<int> (rng.uniform() * 4);
    for (int i = 0; i < actions; ++i)
    {
        const int note = static_cast<int> (rng.uniform() * 128);
        switch (static_cast<int> (rng.uniform() * 13))
        {
            case 0: case 1: case 2: e.noteOn (offset(), note, rng.uniform()); break;
            case 3: case 4:         e.noteOff (offset(), note); break;
            case 5:                 e.strum (offset(), rng.uniform() < 0.5f, rng.uniform(), rng.uniform()); break;
            case 6:                 if (rng.uniform() < 0.1f) e.allNotesOff (offset()); break;
            case 7:
            {
                tkt::Stroke s;
                s.sampleOffset = offset();
                s.string = static_cast<std::uint8_t> (rng.uniform() * 9);
                s.fret = static_cast<std::uint8_t> (rng.uniform() * 25);
                s.velocity = rng.uniform();
                s.palm = rng.uniform();
                s.art = static_cast<tkt::Articulation> (static_cast<int> (rng.uniform() * 10));
                s.up = rng.uniform() < 0.5f;
                s.position = rng.uniform();
                s.bendCents = rng.bipolar() * 400;
                if (rng.uniform() < 0.7f) { e.perform (s); break; }
                s.string = static_cast<std::uint8_t> (s.string % 6); // the bass has five, so one of six is refused
                e.performBass (s);
                if (rng.uniform() < 0.3f) e.performBass (tkt::Release { offset(), s.string });
                break;
            }
            case 8:  e.sustain (offset(), rng.uniform() < 0.5f); break;
            case 9:  e.modWheel (rng.uniform()); e.pitchWheel (rng.bipolar() * 200); break;
            case 10: e.bend (offset(), note, rng.bipolar() * 3000); break;
            case 11:
            {
                const auto k = static_cast<std::size_t> (rng.uniform() * static_cast<float> (tkt::pedalParams().size()));
                e.setPedalParam (static_cast<int> (k), rng.uniform() * tkt::pedalParams()[k].max());
                break;
            }
            default:
            {
                // Who plays the keys goes with the note. An effect has no such parameter, and what a seed does to it does
                // not depend on it. The macros behind it in the table are nothing to an engine.
                const auto& p = tkt::paramTable()[static_cast<std::size_t> (rng.uniform() * static_cast<float> (tkt::ParamId::KeysPlay))];
                e.setParam (p.param, p.min + (p.max - p.min) * rng.uniform());
                if (note < 16) e.setParam (tkt::ParamId::KeysPlay, static_cast<float> (note % 2));
            }
        }
    }
}
