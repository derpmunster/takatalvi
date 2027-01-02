#!/usr/bin/env python3
"""Writes the library's riffs that are kept in short form: content/riffs, bass, drums, solos and chords. Same letters as in make_patterns.py, and

    o7/2:1*8    the same stroke eight times
    o6/4:4?     a soft stroke

A riff counts in sixteenths, whatever its metre. The hand never strikes twice alike, so every accent is a little off, the same way each time
this runs. Files that were written by hand (Murtuma, Kiskot, Routanousu and the first solos) are not touched. All original.
"""
import random, re, sys
from pathlib import Path
import make_patterns as P

ROOT = Path(__file__).resolve().parents[2]
SAY = '# position string fret stroke palm length accent [articulation]'

# file: name, English, what it is and its idea, bpm, metre, root, bars, bass (None: under the guitar), drum bars, order of the drum bars
RIFFS = {
'laukka': ('Laukka', 'gallop', 'A gallop at full speed. The idea: the melody rides on the last two beats, and the ground under it climbs', 184, (4, 4), 'C#1',
  ['m0:2! m0:1 m0:1 m0:2 m0:1 m0:1 h7/2:2 m0:1 m0:1 h7/3:2 h7/2:2_', 'm0:2! m0:1 m0:1 m0:2 m0:1 m0:1 h7/5:2 m0:1 m0:1 h7/3:2 h7/2:2_',
   'm0:2! m0:1 m0:1 m0:2 m0:1 m0:1 h8/3:2 m0:1 m0:1 h8/2:2 h8/3:2', "Do8/5:4! Do8/3:4 m0:2 m0:1 m0:1 o8/2:4'",
   'm3:2! m3:1 m3:1 m3:2 m3:1 m3:1 h7/5:2 m3:1 m3:1 h7/3:2 h7/2:2_', 'm5:2! m5:1 m5:1 m5:2 m5:1 m5:1 h7/7:2 m5:1 m5:1 h7/5:2 h7/7:2',
   'm8:2! m8:1 m8:1 h10:2 m8:1 m8:1 m7:2! m7:1 m7:1 h8:2 m7:1 m7:1', 'Po6:6! Po3:6~14 o3:2 o1:2_'],
  ["o5/2:2! h5/2:1 h5/2:1 h5/2:2 h5/2:1 h5/2:1 o5/2:2 h5/2:2 o5/3:2 h5/2:2", "o5/2:2! h5/2:1 h5/2:1 h5/2:2 x5/2:2 o5/5:2 h5/2:2 o5/3:2 o5/2:2",
   "o5/2:2! h5/2:1 h5/2:1 h5/2:2 h5/2:1 x5/2:1 o4/5:2 x5/2:2 o4/4:2 o4/5:2", "o4/7:4! o4/5:4 h5/2:2 x5/2:2 o4/4:4'",
   "o5/5:2! h5/5:1 h5/5:1 h5/5:2 h5/5:1 x5/5:1 o5/5:2 h5/5:2 o5/3:2 o5/5:2", "o5/7:2!> h5/7:1 h5/7:1 h5/7:2 x5/7:2 o5/7:2 h5/7:2 o5/5:2 o5/7:2",
   "o4/5:2! h4/5:1 h4/5:1 o4/7:2 h4/5:1 x4/5:1 o4/4:2! h4/4:1 h4/4:1 o4/5:2 o4/4:2", "o4/3:6!> o5/5:6 o5/5:2 o5/3:2"],
  {'a': 'K 0 2 3 4 6 7 8 10 11 | S 4 12 | H 0 4 8 12', 'b': 'K 0 4 6 7 | S 4 12 | H 0 4 8 12', 'z': 'K 0 6 | S 4 10 12 14 | C 0 6'}, 'aaabaaaz'),
'jaanmurtaja': ('Jäänmurtaja', 'icebreaker', 'A breakdown. The idea: the same blow over and over, and the silence after it is never as long as you expect', 84, (4, 4), 'C#1',
  ['m0:1! m0:1 r:1 m0:2 m0:1 r:2 Po0:3 r:1 m0:1 m0:1 o1:2~30', "m0:1! m0:1 r:1 m0:2 m0:1 r:2 Po0:3 r:3 o6:2'",
   'm0:1! m0:1 r:1 m0:2 m0:1 r:2 Po0:3 r:1 m0:1 m0:1 o3:2', 'Po1:4!~16 r:2 m0:1 m0:1 Po0:6 r:2',
   'm0:3! m0:3 m0:3 m0:3 o1:2 o0:2_', 'm0:3! m0:3 m0:3 m0:3 o6:2 o5:2_~25',
   'm0:1! r:1 m0:1 m0:1 r:2 m0:1 m0:1 o10:2~35 r:2 o6:2 o3:2', 'Po0:10!~16 r:2 o2:2 o1:2_'], None,
  {'a': 'K 0 1 3 5 12 13 | S 8 | C 0 4 12', 'b': 'K 0 6 7 | S 8 | C 0 8', 'c': 'K 0 3 6 9 14 | S 8 | C 0 4 12', 'd': 'K 0 2 3 6 7 12 | S 8 | C 0 4 8 12', 'z': 'K 0 | S 12 13 14 15 | C 0'}, 'aaabccdz'),
'nietos': ('Nietos', 'snowdrift', 'A groove that leans back. The idea: a low call with a dead scratch in it, answered a little differently each time', 116, (4, 4), 'C#1',
  ['o0:3! m0:1 r:1 x0:1 o3:2 m0:2 o5:1 o6:1^ o5:2_ o3:2', 'o0:3! m0:1 r:1 x0:1 o10:2 m0:2 o8:2 o10:2> x0:1 x0:1',
   'o0:3! m0:1 r:1 x0:1 o3:2 m0:2 o6:1 o5:1_ o3:2~30 o0:2', 'Do8/5:3! x0:1 Do8/3:3 x0:1 Do8/0:4 r:4',
   'o0:3! m0:1 r:1 x0:1 o8/3:2 m0:2 o8/5:1 o8/6:1^ o8/5:2_ o8/3:2', 'o0:3! m0:1 r:1 x0:1 o8/3:2 m0:2 o8/1:2 o8/0:2_ o3:2~30',
   'o5:3! m5:1 r:1 x0:1 o8:2 m5:2 o10:1 o11:1^ o10:2_ o8:2', 'Po3:3! x0:1 Po5:3 x0:1 Po6:2 Po5:2 Po3:2 Po2:2'], None,
  {'a': 'K 0 6 8 11 | S 4 12 | H 0 2 4 6 8 10 12 14', 'b': 'K 0 4 8 | S 4 12 | H 0 4 8', 'z': 'K 0 4 8 | S 4 12 14 15 | H 0 2 4 6 8 10'}, 'aaabaaaz'),
'pyry': ('Pyry', 'snowstorm', 'A tremolo riff. The idea: one cold melody, every note a flurry, and the raised seventh pulls it round', 156, (4, 4), 'C#1',
  ['o7/2:1!*8 o7/5:1*8', 'o7/4:1!*8 o7/1:1*8', 'o7/2:1!*8 o6/4:1*8', 'o6/5:1!*8 o6/4:1*4 o6/2:4~20',
   'o7/5:1!*8 o6/4:1*8', 'o6/2:1!*8 o7/4:1*8', 'o6/5:1!*8 o5/3:1*8', 'o6/4:1!*6 o7/4:1*2 o7/1:4~25 r:4'],
  ['o5/2:2! h5/2:2*2 o5/2:2 h5/2:2 h5/2:2 o5/2:2 h5/2:2', 'o4/4:2! h4/4:2*2 o4/4:2 h4/4:2 h4/4:2 o4/4:2 h4/4:2', 'o5/2:2! h5/2:2*2 o5/2:2 o4/4:2! h4/4:2*2 o4/4:2', 'o4/5:2!> h4/5:2*2 o4/5:2 o4/4:2 h4/4:2 o4/2:4', 'o5/5:2! h5/5:2*2 o5/5:2 o4/4:2! h4/4:2*2 o4/4:2', 'o4/2:2! h4/2:2*2 o4/2:2 h4/2:2 h4/2:2 o4/2:2 h4/2:2', 'o4/5:2! h4/5:2*2 o4/5:2 h4/5:2 h4/5:2 o4/5:2 h4/5:2', 'o4/4:2! h4/4:2*2 o5/4:2 o5/1:4 r:4'],
  {'a': 'K 0 2 4 6 8 10 12 14 | S 2 6 10 14 | H 0 4 8 12', 'b': 'K 0 2 3 4 6 7 8 10 11 12 14 15 | S 4 12 | H 0 4 8 12', 'z': 'K 0 2 4 6 8 | S 4 7 | C 8'}, 'aaaabbbz'),
'vino': ('Vino', 'skew', 'Seven eighths. The idea: two steps and a stumble, with the tritone where the foot misses', 148, (7, 8), 'C#1',
  ['m0:2! m0:2 o6:4~28 m0:2 o5:2 o1:2', 'm0:2! m0:2 o7:4~28 m0:2 o6:2 o3:2', 'm0:2! m0:2 o6:4~28 m0:2 o5:2 o1:2', 'Do8/1:4! Do8/2:4 m0:1 m0:1 m0:2 r:2',
   'o8/8:2! m8/0:2 o8/7:4~28 m8/0:2 o8/5:2 o8/4:2', 'o8/8:2! m8/0:2 o8/10:4~28 m8/0:2 o8/7:2 o8/5:2', 'm0:2! m0:2 o6:2 m0:2 o9:2 m0:2 o11:2', 'Po6:6!~14 Po5:4 Po1:4'], None,
  {'a': 'K 0 2 8 12 | S 4 10 | H 0 4 8 12', 'b': 'K 0 4 8 9 10 | S 4 | C 0 4', 'z': 'K 0 6 10 | S 4 10 12 | C 0 6 10'}, 'aaabaaaz'),
'syvanne': ('Syvänne', 'the deep', 'Slow doom. The idea: the chord stays and two notes sink from it, and it is the major third that sounds wrong', 80, (4, 4), 'C#1',
  ['Po0:12!~14 o4:2 o1:2 | r:8 o6/4:4?', 'Po0:8!~14 Po1:8~16 | r:12 o6/5:4?', 'Po0:12!~14 o8/3:2 o8/2:2 | r:6 o6/4:3? o6/2:3?_', 'Po6:8!~16 o5:4~30 o4:4~30',
   'Po0:12!~14 o4:2 o1:2 | r:8 o6/4:2? o6/5:2?^', 'Po8/3:8!~16 Po8/2:8~16 | r:12 o5/3:4?', 'o8/8:4!~35 o8/7:4~25 o8/3:4~30 o8/2:4~25', 'Po4:6!~16 Po3:2 Po1:8~18'], None,
  {'a': 'K 0 10 | S 8 | H 0 4 8 12', 'b': 'K 0 6 10 | S 8 | C 0 | H 4 8 12', 'z': 'K 0 | S 8 12 14 | C 0'}, 'babababz'),
'naulain': ('Naulain', 'nail gun', 'Machine chugs in threes over a bar of four. The idea: the open note comes every third stroke, until the bar runs out. Two semitones higher than it was first written', 132, (4, 4), 'D#1',
  ['m2:1! m2:1 o3:1 m2:1! m2:1 o3:1 m2:1! m2:1 o5:1 m2:1! m2:1 o3:1 m2:1! m2:1 m2:1 m2:1', 'm2:1! m2:1 o3:1 m2:1! m2:1 o3:1 m2:1! m2:1 o8/3:1 m2:1! m2:1 o8/2:1 r:4',
   'm2:1! m2:1 o3:1 m2:1! m2:1 o3:1 m2:1! m2:1 o5:1 m2:1! m2:1 o3:1 m2:1! m2:1 m2:1 r:1', 'Do8/5:3! m2:1 m2:2 Do8/4:3 m2:1 m2:2 o3:2 r:2',
   'm2:1! m2:1 o8/4:1 m2:1! m2:1 o8/4:1 m2:1! m2:1 o8/5:1 m2:1! m2:1 o8/4:1 m2:1! m2:1 m2:1 m2:1', 'm2:1! m2:1 o8/4:1 m2:1! m2:1 o8/4:1 m2:1! m2:1 o7/5:1 m2:1! m2:1 o7/4:1 r:4',
   'm2:1! r:2 m2:1 r:2 m2:1 r:2 m2:1 r:2 o3:2 o5:2', 'Po2:3! m2:1 Po3:3 r:1 Po5:4 r:2 o3:2'], None,
  {'a': 'K 0 1 3 4 6 7 9 10 12 13 14 15 | S 8 | H 0 4 8 12', 'b': 'K 0 1 3 4 6 7 9 10 | S 8 | H 0 4 8 12', 'c': 'K 0 4 6 10 | S 8 | C 0 6', 'd': 'K 0 3 6 9 12 14 | S 8 | H 0 4 8 12', 'z': 'K 0 4 8 | S 8 12 14 | C 0 4 8'}, 'abacabdz'),
'viima': ('Viima', 'cold wind', 'The fastest one, straight ahead. The idea: a melody blows over an open string and turns into wide chords. Its home is the eighth string', 200, (4, 4), 'F#1',
  ['m8/0:2! m8/0:2 o7/7:2 m8/0:2 m8/0:2 o7/5:2 m8/0:2 o7/3:2', 'm8/0:2! m8/0:2 o7/7:2 m8/0:2 m8/0:2 o7/10:2 m8/0:2 o7/9:2',
   'm8/0:2! m8/0:2 o7/7:2 m8/0:2 m8/0:2 o7/5:2 m8/0:2 o7/3:2', 'Do8/3:6! Do8/5:6 m8/0:2 m8/0:2', 'Do8/8:8! Do8/7:8', 'Do8/3:8! Do8/5:8',
   'o6/2:2! o6/2:2 o6/5:2 o6/2:2 o7/5:2 o6/2:2 o7/3:2 o7/5:2', 'o7/5:2! o7/3:2 o7/2:2 o7/3:2 Do8/3:4 Do8/1:4'], None,
  {'a': 'K 0 6 8 14 | S 4 12 | H 0 4 8 12', 'b': 'K 0 6 8 14 | S 4 12 | C 0 8', 'z': 'K 0 4 8 | S 4 6 12 14 | C 0 8'}, 'aaabbbaz'),
# The second batch
'railo': ('Railo', 'crevasse', 'A figure of seven sixteenths that runs across the bars. The idea: the ground is never where the foot lands, until two chords stand still', 126, (4, 4), 'C#1',
  ['m0:2! m0:1 o8/2:2 m0:1 m0:1 m0:2! m0:1 o8/3:2 m0:1 m0:1 m0:2!', 'm0:1 o8/2:2 m0:1 m0:1 m0:2! m0:1 o8/5:2 m0:1 m0:1 Do8/3:4',
   'm0:2! m0:1 o8/2:2 m0:1 m0:1 m0:2! m0:1 o8/3:2 m0:1 m0:1 m0:2!', 'm0:1 o8/2:2 m0:1 m0:1 m0:2! m0:1 o8/8:2 m0:1 m0:1 Do8/7:4',
   'Po0:7!~14 Po0:7~14 o1:2', 'Po3:5! Po1:7~14 r:4',
   'm0:2! m0:1 o7/2:2 m0:1 m0:1 m0:2! m0:1 o7/3:2 m0:1 m0:1 m0:2!', 'm0:1 o8/8:2 m0:1 m0:1 o6:3! o5:2_ r:2 o3:2 o1:2'], None,
  {'a': 'K 0 2 5 7 9 12 14 | S 8 | H 0 4 8 12', 'b': 'K 0 3 5 7 10 12 | S 8 | H 0 4 8 | C 12', 'c': 'K 0 7 14 | S 8 | C 0 7', 'd': 'K 0 5 | S 8 12 14 | C 0 5', 'z': 'K 0 3 5 | S 8 12 14 | C 5'}, 'ababcdaz'),
'ahtojaa': ('Ahtojää', 'pack ice', 'A heavy swing in twelve eighths. The idea: floes that ride up on each other, each step a little higher, and then all slide back', 150, (12, 8), 'C#1',
  ['o0:4! h0:2 o3:4 h0:2 o5:4 o6:2^ o5:4_ o3:2', 'o0:4! h0:2 o3:4 h0:2 Po1:6~14 r:6', 'o0:4! h0:2 o3:4 h0:2 o8:4 o10:2^ o8:4_ o6:2', 'Po5:6! Po6:6 Po5:4 Po3:2 Po1:6~14',
   'm0:2!*3 Do8/3:6 m0:2*3 Do8/5:6', 'm0:2!*3 Do8/8:6 Do8/7:6 Do8/3:6', 'm0:2!*3 Do8/3:6 m0:2*3 Do8/2:6', 'Po6:6! Po5:6 Po3:6 r:2 o3:2 o1:2'], None,
  {'a': 'K 0 4 12 16 | S 6 18 | H 0 4 6 10 12 16 18 22', 'b': 'K 0 4 12 | S 6 18 20 22 | H 0 4 6 10 | C 12', 'c': 'K 0 2 4 12 14 16 | S 6 18 | C 0 | H 6 12 18', 'd': 'K 0 6 12 18 22 | S 6 18 | C 0 6 12', 'z': 'K 0 6 12 | S 6 18 20 22 | C 0 6 12'}, 'abadcdcz'),
'tuisku': ('Tuisku', 'drifting snow', 'Fast chords over a hardcore beat. The idea: the chords push ahead of the beat, and a quick turn of three notes whirls up between low chugs', 176, (4, 4), 'C#1',
  ['Do7/2:2!*3 Do7/5:4 Do7/3:2 Do7/3:4', "Do7/2:2!*2 Do7/2:2' Do7/7:4 Do7/8:2 Do7/7:4", 'Do7/2:2!*3 Do7/5:4 Do7/3:2 Do7/3:4', 'Do8/8:4! Do8/7:4 Do8/3:2*2 Do8/5:4',
   'm0:2! m0:2 o7/2:1 o7/3:1^ o7/5:2^ m0:2 m0:2 o7/5:1 o7/7:1^ o7/8:2^', "m0:2! m0:2 o7/2:1 o7/3:1^ o7/5:2^' Do8/8:4 Do8/7:4",
   'm0:2! m0:2 o7/2:1 o7/3:1^ o7/5:2^ m0:2 m0:2 o7/7:1 o7/8:1^ o7/10:2^', 'Do8/8:4! Do8/7:4 Do8/3:4 Do7/3:4'], None,
  {'a': 'K 0 2 6 10 14 | S 4 12 | H 0 4 8 12', 'b': 'K 0 2 8 10 | S 4 12 | H 0 2 4 6 8 10 12 14', 'z': 'K 0 4 8 | S 4 12 14 | C 0 4 8'}, 'aaazbbbz'),
'halla': ('Halla', 'night frost', 'A melody over chords at walking pace. The idea: a sigh of three notes stays where it is while the chord under it changes, and turns from sad to bitter', 92, (4, 4), 'C#1',
  ['Po0:4! o6/4:4~20 o6/5:2^ o6/4:2_ o6/2:4', 'Po8/3:4! o6/4:4~20 o6/2:2 o6/0:2 o6/2:4', 'Po8/5:4! o6/7:4~20 o6/5:2 o6/4:2? o6/2:4', 'Po3:4! o6/4:6~25 o6/2:2_ o6/0:4',
   'Po0:4! o5/4:4~20 o5/5:2^ o5/4:2_ o5/2:4', 'Po8/3:4! o5/2:4~20 o6/5:2 o6/4:2? o6/2:4', 'Po8/1:4! o6/3:4~25 o6/5:2 o6/7:2^ o6/5:4_', 'Po8/2:6! o8/0:2 o3:4 o1:4~20'],
  ['o5/2:8! o5/2:2 h5/2:2 o5/2:4', 'o4/5:8! o4/5:2 h4/5:2 o4/5:4', 'o4/7:10! h4/7:2 o4/7:4', 'o5/5:4! h5/5:8 o5/5:4', 'o5/2:4! o5/2:6~16 o5/2:6', 'o4/5:8! o4/5:4 h4/5:4', 'o4/3:4! o4/3:6~16 h4/3:6', 'o4/4:6! o4/2:2 o5/5:4> o5/3:4'],
  {'a': 'K 0 8 10 | S 4 12 | H 0 2 4 6 8 10 12 14', 'b': 'K 0 3 8 10 | S 4 12 | C 0 | H 4 6 8 10 12 14', 'z': 'K 0 6 8 | S 4 12 14 | C 0'}, 'aaaabaaz'),
'lohkare': ('Lohkare', 'boulder', 'Sludge, slower than walking. The idea: the lowest string is pushed out of tune by its own weight, and the stops are as heavy as the strokes', 66, (4, 4), 'C#1',
  ['Po0:6!~14 o0:2 o3:4+100~20 o1:4', 'Po0:6!~14 o0:2 o6:4~25 o5:2_ o3:2', 'Po0:6!~14 o0:2 o3:4+100~20 o5:2 o6:2^', 'Po5:8!~14 Po3:4 Po1:4',
   'o0:2! r:2 o0:2 r:2 o1:4~25 r:4', 'o0:2! r:2 o0:2 r:2 Po6:6~14 r:2', 'o0:2! r:2 o0:2 r:2 o10:4+100~20 o8:2 o6:2_', 'Po5:4! Po3:4 r:4 o3:2 o1:2'],
  ['o5/2:6! h5/2:2 o5/5:4+100~16 o5/3:4', 'o5/2:6! h5/2:2 o5/8:4~16 o5/7:2_ o5/5:2', 'o5/2:6! h5/2:2 o5/5:4+100~16 o5/7:2 o5/8:2^', 'o5/7:8!~16 o5/5:4 o5/3:4~16',
   'o5/2:2! r:2 o5/2:2 r:2 o5/3:4~16 r:4', 'o5/2:2! r:2 o5/2:2 r:2 o5/8:6~16 r:2', 'o5/2:2! r:2 o5/2:2 r:2 o4/7:4+100~16 o4/5:2 o4/3:2_', 'o5/7:4! o5/5:4 r:4 o5/5:2 o5/3:2'],
  {'a': 'K 0 6 10 | S 8 | H 0 4 8 12', 'b': 'K 0 8 | S 4 12 | C 0 8', 'c': 'K 0 4 | S 8 | C 0 4', 'z': 'K 0 4 | S 8 10 12 | C 0 4'}, 'aaabcccz'),
'hyrsky': ('Hyrsky', 'surge', 'Five to the bar. The idea: a wave that climbs a step further in every bar before it breaks, and the fifth beat is where it falls', 140, (5, 4), 'C#1',
  ['m0:2! m0:2 o8/2:2 m0:2 o8/3:2 m0:2 o8/2:2 m0:2 o3:2 o1:2_', 'm0:2! m0:2 o8/2:2 m0:2 o8/5:2 m0:2 o8/3:2 m0:2 o8/2:4~20', 'm0:2! m0:2 o8/2:2 m0:2 o8/5:2 m0:2 o8/7:2 m0:2 o8/8:2 o8/7:2_', 'Do8/8:6! Do8/7:6 Do8/3:8~14',
   'Po0:6! Po3:6 Po5:8~14', 'Po0:6! Po3:6 Po6:4 Po5:4', 'Po0:6! Po5:6 Po8/5:8~14', 'm0:1! m0:1 m0:2 o8/2:2 m0:2 o3:4~20 r:4 o3:2 o1:2_'], None,
  {'a': 'K 0 2 6 10 16 | S 4 12 | H 0 4 8 12 16', 'b': 'K 0 6 12 14 | S 4 16 | C 0 6', 'c': 'K 0 6 8 12 | S 4 16 | C 0 12 | H 4 8 16', 'z': 'K 0 1 2 8 | S 4 12 14 16 18 | C 0'}, 'aaabcccz'),
'jannite': ('Jännite', 'voltage', 'A machine on one note. The idea: only the jab on top moves, a half step at a time, and the current cuts out just when one waits for it', 118, (4, 4), 'C#1',
  ["m0:2! m0:2 m0:2 o7/2:2' m0:2 m0:2 o7/2:2' m0:2", "m0:2! m0:2 m0:2 o7/2:2' m0:2 m0:2 o7/3:2' m0:2", "m0:2! m0:2 m0:2 o7/2:2' m0:2 m0:2 o7/5:2' m0:2", "m0:2! m0:2 m0:2 o7/5:2' o7/3:2' r:6",
   'Do0:4! m0:2 m0:2 Do1:4 m0:2 m0:2', 'Do0:4! m0:2 m0:2 Do3:4 Do1:4', 'Do0:4! m0:2 m0:2 Do6:4 Do5:4', 'm0:1!*4 r:4 m0:1!*4 o3:2 o1:2'], None,
  {'a': 'K 0 4 8 12 | S 4 12 | H 2 6 10 14', 'b': 'K 0 4 8 | S 4 8 | H 2 6', 'c': 'K 0 4 8 12 14 | S 4 12 | C 0 8 | H 2 6 10', 'z': 'K 0 1 2 3 8 9 10 11 | S 12 14 | C 0 8'}, 'aaabcccz'),
'tykky': ('Tykky', 'crown snow', 'Broken chords that ring into each other, for a clean guitar. The idea: one more flake on the branch in each bar, until the major third bends it', 76, (4, 4), 'C#1',
  ['o0:16! | r:2 o7/2:14 | r:4 o6/4:12 | r:6 o4/2:10 | r:10 o5/4:6 | r:12 o3/1:4', 'o8/3:16! | r:2 o6/0:14 | r:4 o5/4:12 | r:6 o4/2:10 | r:12 o3/2:4',
   'o8/0:16! | r:2 o6/2:14 | r:4 o5/4:12 | r:6 o4/4:10 | r:12 o3/2:4', 'o8/1:16! | r:2 o6/3:14 | r:4 o5/5:12 | r:6 o4/5:10 | r:10 o3/4:6',
   'o0:16! | r:2 o7/2:14 | r:4 o6/4:12 | r:6 o4/2:10 | r:8 o3/1:8 | r:12 o2/2:4', 'o8/3:16! | r:2 o6/0:14 | r:4 o5/4:12 | r:6 o4/2:10 | r:8 o3/2:8 | r:12 o2/0:4',
   'o8/5:16! | r:2 o6/2:14 | r:4 o5/2:12 | r:6 o4/4:10 | r:8 o3/4:8 | r:12 o2/2:4', 'o8/2:12! o3:2 o1:2_ | r:2 o6/4:10 | r:4 o5/3:8 | r:6 o4/4:6 | r:8 o3/1:4?'],
  ['o5/2:12! h5/2:4', 'o4/5:12! h4/5:4', 'o4/2:12! h4/2:4', 'o4/3:10!~16 h4/3:6', 'o5/2:8! h5/2:8', 'o4/5:8! h4/5:8', 'o4/7:8!~16 o4/7:8', 'o4/4:12!~16 o5/5:2 o5/3:2_'],
  {'a': 'K 0 | H 8', 'b': 'K 0 10 | S 8 | H 0 4 8 12', 'z': 'K 0 | S 8 12 14 | H 0 4'}, 'aaaabbbz'),
# The third batch
'hanki': ('Hanki', 'snow crust', 'A heavy waltz. The idea: the crust carries two steps and gives way under the third', 126, (3, 4), 'C#1',
  ['Po0:4! m0:2 m0:2 o8/3:2 o8/2:2_', 'Po0:4! m0:2 m0:2 o6:4~25', 'Po3:4! m0:2 m0:2 o8/5:2 o8/3:2', 'Po5:4! Po3:4 Po1:4~14',
   'Po0:4! Do8/3:2*2 Do8/2:4', 'Po0:4! Do8/5:2*2 Do8/3:4', 'Po8:8!~14 Po6:4', 'm0:2! m0:2 r:4 o3:2 o1:2_'], None,
  {'a': 'K 0 2 | S 8 | H 0 4 8', 'b': 'K 0 4 6 | S 8 | C 0 | H 4 8', 'z': 'K 0 2 | S 4 8 10 | C 0'}, 'aaazbbbz'),
'uhku': ('Uhku', 'water on the ice', 'A strut. The idea: the third is major down at the bottom, and everything around it denies that', 98, (4, 4), 'C#1',
  ['o0:3! o0:1 o1:1 o4:1^ o1:2_ o0:2 o4:2 m0:2 o0:2', 'o0:3! o0:1 o1:1 o4:1^ o1:2_ o7:2 o8:2^ o7:4_~25', 'o0:3! o0:1 o1:1 o4:1^ o1:2_ o0:2 o4:2 o8/2:1 o8/3:1^ o8/2:2_', 'Do8/5:4! Do8/3:4 Do8/2:2 r:2 o4:2 o1:2_',
   'Po5:4! o1:1 o4:1^ o1:2_ Po1:4~14 m0:2 m0:2', 'Po5:4! o1:1 o4:1^ o1:2_ Po8:6~14 r:2', 'Po5:4! o8:1 o10:1^ o8:2_ Po7:4 Po5:4', 'o0:3! o0:1 r:4 o8:2 o7:2_ o4:2 o1:2_'], None,
  {'a': 'K 0 3 10 | S 4 12 | H 0 2 4 6 8 10 12 14', 'b': 'K 0 8 11 | S 4 12 | C 0 | H 4 8 12', 'z': 'K 0 3 8 | S 4 12 14 | C 0 | H 4 8'}, 'aaazbbbz'),
'jyry': ('Jyry', 'rumble', 'Thrash on one string. The idea: it creeps up a half step at a time until the neck runs out, and comes down in chords the same way', 168, (4, 4), 'C#1',
  ['m0:1! m0:1 m0:2 o1:2 m0:2 o2:2 m0:2 o3:2 m0:2', 'm0:1! m0:1 m0:2 o4:2 m0:2 o5:2 m0:2 o6:4~20', 'm0:1! m0:1 m0:2 o6:2 m0:2 o5:2 m0:2 o4:2 m0:2', 'o3:2! o2:2_ o1:2_ r:2 Po0:4 r:4',
   'Do8/7:2!*2 m0:1 m0:1 m0:2 Do8/6:2*2 m0:1 m0:1 m0:2', 'Do8/5:2!*2 m0:1 m0:1 m0:2 Do8/4:2*2 m0:1 m0:1 m0:2', 'Do8/3:2!*2 m0:1 m0:1 m0:2 Do8/8:4 Do8/7:4', 'm0:1!*6 m0:2 o6:2 o5:2_ o3:2 o1:2_'], None,
  {'a': 'K 0 1 2 6 8 10 14 | S 4 12 | H 0 4 8 12', 'b': 'K 0 2 4 5 6 8 10 12 13 14 | S 4 12 | C 0 8', 'y': 'K 0 2 8 | S 4 10 12 14 | C 0 8', 'z': 'K 0 1 2 3 4 5 6 | S 8 12 14 | C 0'}, 'aaaybbbz'),
'kaiku': ('Kaiku', 'echo', 'Stabs with air around them. The idea: the hand plays its own echo, each time shorter and more muffled, and the low string answers from underneath', 108, (4, 4), 'C#1',
  ["Do7/2:2!' r:1 Dh7/2:2' r:1 Dt7/2:2' r:2 m0:2 m0:2 o3:2", "Do7/5:2!' r:1 Dh7/5:2' r:1 Dt7/5:2' r:2 m0:2 m0:2 o1:2", "Do7/3:2!' r:1 Dh7/3:2' r:1 Dt7/3:2' r:2 m0:2 o8/3:2 o8/2:2_", "Po0:3!' Ph0:3' Pt0:3' r:3 o3:2 o1:2_",
   "Do7/7:2!' r:1 Dh7/7:2' r:1 Do7/5:2!' r:1 Dh7/5:2' r:1 Do7/3:4", "Do7/2:2!' r:1 Dh7/2:2' r:1 Dt7/2:2' r:4 m0:2 m0:2", "Do7/8:2!' r:1 Dh7/8:2' r:1 Do7/7:2!' r:1 Dh7/7:2' r:1 Do7/5:4", "Po6:3!' Ph6:3' Po5:3!' Ph5:3' o8/5:2 o8/8:2"], None,
  {'a': 'K 0 3 10 | S 4 12 | H 2 6 8 10 14', 'b': 'K 0 6 12 | S 4 12 | C 0 | H 2 8 10 14', 'z': 'K 0 3 6 | S 4 12 14 | C 0'}, 'aaazbabz'),
'nuoska': ('Nuoska', 'packing snow', 'Nine eighths. The idea: three even steps and a heavy one, as if something stuck to one boot', 108, (9, 8), 'C#1',
  ['Po0:4! m0:4 o3:4 o1:6~20', 'Po0:4! m0:4 o6:4 o5:2_ o3:2 o1:2_', 'Po0:4! m0:4 o3:4 o8/3:6~25', 'Po8/5:6!~14 Po8/3:6~14 Po8/2:6~14',
   'm0:2!*2 Do8/3:4 Do8/2:4 m0:2*3', 'm0:2!*2 Do8/5:4 Do8/3:4 m0:2*3', 'm0:2!*2 Do8/8:4 Do8/7:4 Do8/3:6', 'Po0:4! r:4 Po0:4 r:2 o3:2 o1:2_'], None,
  {'a': 'K 0 8 12 | S 4 | H 0 4 8 12 16', 'b': 'K 0 2 8 14 16 | S 4 12 | C 0 | H 8', 'z': 'K 0 8 | S 4 12 16 | C 0 8'}, 'aaazbbbz'),
'ukkonen': ('Ukkonen', 'thunder', 'Upright and proud, a tune over its own chords. The idea: the melody climbs one step higher on every chord, and the gallop under it waits for its turn', 120, (4, 4), 'C#1',
  ['Do7/2:4! o6/4:2 o6/5:2^ o6/7:4^~20 o6/5:2_ o6/4:2_', 'Do8/3:4! o6/5:2 o6/7:2^ o6/9:4^~20 o6/7:2_ o6/5:2_', 'Do8/5:4! o6/7:2 o5/4:2 o5/5:4^~20 o5/4:2_ o6/7:2', 'Do7/2:4! o5/4:4~20 o6/7:4 o6/4:4',
   'm0:2! m0:1 m0:1 Do7/2:4 m0:2 m0:1 m0:1 Do7/5:4', 'm0:2! m0:1 m0:1 Do8/3:4 m0:2 m0:1 m0:1 Do8/5:4', 'm0:2! m0:1 m0:1 Do7/2:4 m0:2 m0:1 m0:1 Do7/7:4', 'Do8/8:4! Do8/3:4 Do8/2:4 Do8/5:4'],
  ['o5/2:4! h5/2:2 h5/2:6 o5/2:4', 'o4/5:4! h4/5:4 o4/5:6 h4/5:2', 'o4/7:4! h4/7:4 o4/7:6 h4/7:2', 'o5/2:4! h5/2:8 o5/2:4',
   'o5/2:2! h5/2:1 h5/2:1 o5/2:4 h5/2:2 h5/2:1 h5/2:1 o5/5:4', 'o5/2:2! h5/2:1 h5/2:1 o4/5:4 h5/2:2 h5/2:1 h5/2:1 o5/0:4', 'o5/2:2! h5/2:1 h5/2:1 o5/2:4 h5/2:2 h5/2:1 h5/2:1 o4/2:4~16', 'o5/3:4! o4/5:4 o4/4:4 o5/0:4'],
  {'a': 'K 0 8 | S 4 12 | H 0 2 4 6 8 10 12 14', 'b': 'K 0 2 3 8 10 11 | S 4 12 | H 0 4 8 12', 'z': 'K 0 4 8 | S 4 8 12 14 | C 0'}, 'aaaabbbz'),
'viiru': ('Viiru', 'streak', 'The left hand does the work. The idea: a small turn of three notes moves about over a still low string, and ends up inside the chords', 140, (4, 4), 'C#1',
  ['m0:2! o8/2:1 o8/3:1^ o8/2:2_ m0:2 o8/5:1 o8/7:1^ o8/5:2_ m0:2 o3:2', 'm0:2! o8/2:1 o8/3:1^ o8/2:2_ m0:2 o8/8:1 o8/10:1^ o8/8:2_ o8/7:4_~20', 'm0:2! o8/2:1 o8/3:1^ o8/2:2_ m0:2 o8/5:1 o8/7:1^ o8/5:2_ m0:2 o6:2', 'o5:1! o6:1^ o5:2_ o3:1 o4:1^ o3:2_ o1:1 o3:1^ o1:2_ o0:4_',
   'Po0:4! o8/7:1 o8/8:1^ o8/7:2_ Po3:4 o8/7:1 o8/8:1^ o8/7:2_', 'Po5:4! o8/7:1 o8/8:1^ o8/7:2_ Po6:4 o8/7:1 o8/8:1^ o8/7:2_', 'Po8:4! o7/7:1 o7/8:1^ o7/7:2_ Po6:4 Po5:4', 'm0:2! o8/2:1 o8/3:1^ o8/2:2_ m0:2 r:4 o3:2 o1:2_'], None,
  {'a': 'K 0 2 6 8 14 | S 4 12 | H 0 2 4 6 8 10 12 14', 'b': 'K 0 6 8 | S 4 12 | C 0 8 | H 4 12', 'z': 'K 0 4 8 | S 4 12 14 | C 0'}, 'aaazbbaz'),
'pohja': ('Pohja', 'the bottom', 'The slowest one. The idea: the chord lies on the bottom, and one note above it looks up and sinks back', 56, (4, 4), 'C#1',
  ['Po0:12!~14 o0:4? | r:6 o5/4:10~25', 'Po0:16!~14 | r:4 o5/5:8~25 o5/4:4?', 'Po8/3:16!~14 | r:6 o5/7:10~25', 'Po8/1:16!~14 | r:4 o5/5:8~25 o5/4:4?',
   'Po0:8!~14 Po6:8~14', 'Po5:8!~14 Po3:8~14', 'Po0:8!~14 Po8:8~14', 'Po7:6! r:4 o3:2 o1:4_~25'],
  ['o5/2:12! h5/2:4', 'o5/2:16!', 'o4/5:16!~16', 'o4/3:16!~16', 'o5/2:8! o5/8:8~16', 'o5/7:8!~16 o5/5:8~16', 'o5/2:8! o4/5:8~16', 'o4/4:6! r:4 o5/5:2 o5/3:4_'],
  {'a': 'K 0 10 | S 8 | C 0 | H 4 12', 'b': 'K 0 6 8 | S 4 12 | C 0 8', 'z': 'K 0 | S 8 10 12 | C 0'}, 'aaaabbbz'),
# The fourth batch: half of it is at home on other notes than C#
'puuska': ('Puuska', 'gust', 'The fastest beat there is, and chords that hardly move. The idea: each chord is blown full for a whole bar and stops for a breath, and then the tune rises out of it', 200, (4, 4), 'F#1',
  ['Do8/0:2!*7 r:2', 'Do8/8:2!*7 r:2', 'Do8/3:2!*7 r:2', 'Do8/7:2!*4 Do8/5:2*3 r:2', 'o6/2:2!*4 o6/5:2*3 r:2', 'o6/10:2!*4 o6/9:2*3 r:2', 'o6/7:2!*4 o6/5:2*3 r:2', 'o6/4:2!*4 Do8/3:4 Do8/1:4'], None,
  {'a': 'K 0 4 8 12 | S 2 6 10 14 | H 0 4 8 12', 'b': 'K 0 2 4 6 8 10 12 14 | S 4 12 | C 0 8', 'z': 'K 0 2 4 6 8 12 | S 4 10 14 | C 0 8'}, 'aaaabbbz'),
'kohva': ('Kohva', 'rotten ice', 'Eleven eighths. The idea: two bars of walking that look safe, and the last step is always half a foot too long', 138, (11, 8), 'C#1',
  ['m0:2!*2 o3:4 m0:2*2 o1:4 Do8/3:6', 'm0:2!*2 o3:4 m0:2*2 o5:4 Do8/2:6', 'm0:2!*2 o3:4 m0:2*2 o1:4 Do8/5:6', 'Po1:8!~14 Po3:8~14 Po0:6~14',
   'o8/2:4! o8/3:4 o8/5:4 o8/7:4^ o8/3:6~20', 'o8/2:4! o8/3:4 o8/7:4 o8/8:4^ o8/7:6_~20', 'Po8/2:8!~14 Po8/3:8~14 Po8/5:6', 'm0:2!*2 r:4 m0:2*2 r:4 o3:4 o1:2_'], None,
  {'a': 'K 0 2 8 10 16 | S 4 12 | H 0 4 8 12 16 20', 'b': 'K 0 8 | S 4 12 16 | C 0 8', 'z': 'K 0 2 8 10 | S 4 12 16 20 | C 0'}, 'aaabbbbz'),
'kide': ('Kide', 'crystal', 'Broken chords in six eighths, for a clean guitar. The idea: open strings ring through every chord, and the top note walks down a stair', 120, (6, 8), 'F#1',
  ['o8/0:12! | r:2 o6/2:10 | r:4 o5/4:8 | r:6 o3/2:6 | r:8 o4/4:4 | r:10 o2/2:2', 'o7/3:12! | r:2 o6/2:10 | r:4 o5/0:8 | r:6 o3/2:6 | r:8 o4/0:4 | r:10 o2/3:2',
   'o8/3:12! | r:2 o6/0:10 | r:4 o5/4:8 | r:6 o3/2:6 | r:8 o4/2:4 | r:10 o2/5:2', 'o6/0:12! | r:2 o5/2:10 | r:4 o4/2:8 | r:6 o2/0:6 | r:8 o3/1:4 | r:10 o1/0:2',
   'o8/0:12! | r:2 o5/4:10 | r:4 o4/4:8 | r:6 o1/5:6~20 | r:8 o3/2:4 | r:10 o2/2:2', 'o7/3:12! | r:2 o5/0:10 | r:4 o4/0:8 | r:6 o1/2:6~20 | r:8 o3/2:4 | r:10 o2/3:2',
   'o7/0:12! | r:2 o5/2:10 | r:4 o4/4:8 | r:6 o1/2:6 | r:8 o2/3:4 | r:10 o3/4:2', 'o7/2:10! o8/2:2 | r:2 o5/4:8 | r:4 o4/3:6 | r:6 o3/1:4'],
  ['o4/2:12!~14', 'o5/3:12!', 'o4/5:12!~14', 'o5/5:12!', 'o4/2:12!~14', 'o5/3:12!', 'o4/7:12!~14', 'o5/2:4! o4/1:6 o4/4:2'],
  {'a': 'K 0 | S 6 | H 0 2 4 6 8 10', 'b': 'K 0 10 | S 6 | H 0 2 4 6 8', 'z': 'K 0 | S 6 10 | H 0 2 4'}, 'aaabaabz'),
'valkea': ('Valkea', 'white fire', 'Old-school metal on the middle strings. The idea: a pedal that never stops and a chord that always comes one stroke too early', 132, (4, 4), 'E2',
  ['m6/0:2!*3 Do6/3:2 m6/0:2*2 Do6/5:4', 'm6/0:2!*3 Do6/3:2 m6/0:2*2 Do6/2:4', 'm6/0:2!*3 Do6/3:2 m6/0:2*2 Do6/7:4', 'Do6/8:4! Do6/7:4 Do6/5:4 Do6/2:4',
   'Do6/0:6! Do6/8:6 Do6/7:4', 'Do6/5:6! Do6/3:6 Do6/2:4', 'Do6/0:6! Do6/8:6 Do6/10:4', 'o5/2:2! o5/0:2_ o6/3:2 o6/2:2_ Do6/3:4 Do6/2:4'], None,
  {'a': 'K 0 6 8 | S 4 12 | H 0 2 4 6 8 10 12 14', 'b': 'K 0 6 8 10 | S 4 12 | C 0 6 | H 8 12', 'z': 'K 0 8 | S 4 12 14 | C 8'}, 'aaazbbbz'),
'ruoska': ('Ruoska', 'whip', 'Short runs on the lowest string and a crack at the end of each. The idea: the run is always the same, the crack never lands on the same chord, and then the arm has to come back', 152, (4, 4), 'C#1',
  ['m0:1!*6 Do8/3:3 r:1 m0:1*4 o1:2', 'm0:1!*6 Do8/5:3 r:1 m0:1*4 o3:2', 'm0:1!*6 Do8/3:3 r:1 m0:1*4 o6:2', 'o8/8:2! o8/7:2_ o8/3:2 o8/2:2_ Po0:4 r:4',
   'Po0:2! r:2 m0:1*4 Po1:2 r:2 m0:1*4', 'Po3:2! r:2 m0:1*4 Po6:2 r:2 m0:1*4', 'Po5:2! r:2 m0:1*4 Po3:2 r:2 m0:1*4', 'm0:1!*8 r:4 o3:2 o1:2_'], None,
  {'a': 'K 0 1 2 3 4 5 10 11 12 13 | S 6 14 | H 0 4 8 12', 'b': 'K 0 4 5 6 7 8 12 13 14 15 | S 2 10 | C 0 8', 'y': 'K 0 2 4 6 8 | S 4 12 14 | C 0 8', 'z': 'K 0 1 2 3 4 5 6 7 | S 8 12 14 | C 0'}, 'aaaybbbz'),
'sohjo': ('Sohjo', 'slush', 'Fuzz that wades in twelve eighths. The idea: every step sinks in and has to be pulled out again, and halfway the line climbs out and looks around', 96, (12, 8), 'F#1',
  ['Po8/0:6! o8/3:4 o8/0:2 o8/5:4 o8/6:2^ o8/5:4_ o8/3:2', 'Po8/0:6! o8/3:4 o8/0:2 Po8/1:8~14 r:4', 'Po8/0:6! o8/3:4 o8/0:2 o8/7:4 o8/8:2^ o8/7:4_ o8/5:2', 'Po8/3:6! Po8/5:6 Po8/6:8~14 r:4',
   'Po8/0:12!~14 o6/5:4~30 o6/4:2 o6/2:6~25', 'Po8/1:12!~14 o6/3:4~30 o6/5:2 o6/7:6~25', 'Po8/0:12!~14 o6/9:4~30 o6/7:2_ o6/5:6~25', 'Po8/6:6! Po8/5:6 Po8/3:6 r:2 o8/3:2 o8/1:2_'], None,
  {'a': 'K 0 10 12 | S 6 18 | H 0 4 6 10 12 16 18 22', 'b': 'K 0 12 16 | S 6 18 | C 0 | H 6 10 12 18 22', 'z': 'K 0 6 12 | S 6 18 20 22 | C 0 6'}, 'aaazbbbz'),
'kajo': ('Kajo', 'glimmer', 'Wide chords with a light in them. The idea: the same two high notes shine through four chords, until the riff starts to walk towards them', 104, (4, 4), 'B1',
  ['Po7/0:16!~14 | r:6 o4/4:4~20 | r:10 o3/4:6~25', 'Do7/3:16!~14 | r:6 o4/4:4~20 | r:10 o3/2:6~25', 'Po8/1:16!~14 | r:6 o4/5:4~20 | r:10 o3/4:6~25', 'Do8/3:16!~14 | r:6 o4/2:4~20 | r:10 o3/2:6~25',
   'Do7/0:2!*4 Do7/3:2*4', 'Do7/5:2!*4 Do7/3:2*4', 'Do7/0:2!*4 Do7/8:2*4', 'Do7/7:4! Do7/5:4 Do7/3:4 Do7/2:4'],
  ['o4/7:16!~14', 'o5/3:16!~14', 'o4/3:16!~14', 'o4/5:16!~14', 'o4/7:2! h4/7:2*3 o5/3:2 h5/3:2*3', 'o5/5:2! h5/5:2*3 o5/3:2 h5/3:2*3', 'o4/7:2! h4/7:2*3 o4/3:2 h4/3:2*3', 'o4/2:4! o5/5:4 o5/3:4 o3/4:4'],
  {'a': 'K 0 6 | S 8 | C 0 | H 4 8 12', 'b': 'K 0 2 6 8 10 | S 4 12 | H 0 2 4 6 8 10 12 14', 'z': 'K 0 4 8 | S 4 8 12 14 | C 0'}, 'aaaabbbz'),
'kuilu': ('Kuilu', 'chasm', 'A breakdown with nothing under the feet. The idea: a blow, a long drop in silence, and the second half answers with an octave that falls', 88, (4, 4), 'C#1',
  ['Po0:4!~14 r:2 m0:1 m0:1 Po0:2 r:6', 'Po0:4!~14 r:2 m0:1 m0:1 Po1:2 r:2 o8:2 o7:2_', 'Po0:4!~14 r:2 m0:1 m0:1 Po0:2 r:2 m0:1 m0:1 Po3:2', 'Po6:6!~14 r:2 Po5:6~14 r:2',
   'm0:3! m0:3 m0:2 o12:4~30 o0:4', 'm0:3! m0:3 m0:2 o8/10:4~30 o0:4', 'm0:3! m0:3 m0:2 o13:2 o12:2_ o0:4', 'Po0:4! r:8 o3:2 o1:2_'], None,
  {'a': 'K 0 6 7 8 | S 12 | C 0', 'b': 'K 0 6 7 8 14 | S 12 | C 0 8', 'c': 'K 0 3 6 12 | S 8 | C 0 12', 'z': 'K 0 | S 8 12 14 | C 0'}, 'ababcccz'),
# The fifth batch: two of them play with the kill switch (KILL, below)
'virta': ('Virta', 'current', 'One chord, and the kill switch plays the rhythm. The idea: the hand only holds the chord, the thumb chops it up, and the bass goes on underneath as if nothing had happened', 112, (4, 4), 'C#1',
  ['Po0:12!~14 m0:2 m0:2', 'Po0:12!~14 o6:2 o5:2_', 'Po3:12!~14 m0:2 m0:2', 'Po1:8!~14 m0:1 m0:1 r:2 o3:2 o1:2_',
   'm0:2! m0:1 m0:1 Po0:4 m0:2 m0:1 m0:1 Po3:4', 'm0:2! m0:1 m0:1 Po0:4 m0:2 m0:1 m0:1 Po6:4', 'm0:2! m0:1 m0:1 Po0:4 m0:2 m0:1 m0:1 Po8:4', 'Po5:8!~14 r:4 o3:2 o1:2_'], None,
  {'a': 'K 0 3 6 | S 8 | H 0 4 8 12 | K 12 14', 'b': 'K 0 2 3 8 10 11 | S 4 12 | H 0 4 8 12', 'z': 'K 0 4 | S 8 12 14 | C 0'}, 'aaaabbbz'),
'romu': ('Romu', 'scrap', 'A march of a broken machine. The idea: short stabs with holes between them, and when a chord is held at last, nobody believes it', 126, (4, 4), 'F#1',
  ["m8/0:1! m8/0:1 r:2 Do8/6:3' r:1 m8/0:1 m8/0:1 r:2 Do8/5:3' r:1", "m8/0:1! m8/0:1 r:2 Do8/8:3' r:1 m8/0:1 m8/0:1 r:2 Do8/6:3' r:1", "m8/0:1! m8/0:1 r:2 Do8/6:3' r:1 m8/0:1 m8/0:1 r:2 Do8/5:3' r:1", 'Po8/1:8!~14 Po8/0:8',
   'Po8/0:12! o8/3:2 o8/1:2_', 'Po8/6:12!~14 o8/4:2 o8/3:2_', 'Po8/0:12! o8/8:2 o8/6:2_', 'm8/0:1!*4 r:4 m8/0:1!*4 o8/3:2 o8/1:2_'], None,
  {'a': 'K 0 1 8 9 | S 4 12 | H 0 2 4 6 8 10 12 14', 'b': 'K 0 6 | S 8 | C 0 8', 'c': 'K 0 3 6 | S 4 12 | C 0 | H 4 8 12', 'z': 'K 0 1 2 3 8 9 10 11 | S 12 14 | C 0'}, 'aaabcccz'),
'tahko': ('Tahko', 'grindstone', 'A stomp in twelve eighths. The idea: the stone turns evenly, and the blade is pressed a little harder against it every time round', 174, (12, 8), 'C#1',
  ['m0:4! m0:2 Po3:4 m0:2 m0:4 m0:2 Po1:6', 'm0:4! m0:2 Po3:4 m0:2 Po5:4 Po6:2 Po5:6', 'm0:4! m0:2 Po3:4 m0:2 m0:4 m0:2 Po8:6', 'o6:4! o5:2_ o3:4 o1:2_ Po0:6 r:6',
   'Do7/2:4! Do7/2:2 Do7/5:4 m0:2 Do7/3:6 m0:2*3', 'Do7/2:4! Do7/2:2 Do7/5:4 m0:2 Do7/7:6 m0:2*3', 'Do7/2:4! Do7/2:2 Do7/5:4 m0:2 Do7/8:6 Do7/7:6', 'Po6:6! Po5:6 r:6 o3:4 o1:2_'], None,
  {'a': 'K 0 4 12 16 | S 6 18 | H 0 4 6 10 12 16 18 22', 'b': 'K 0 6 12 18 | S 6 18 | H 0 4 6 10 12 16 18 22', 'z': 'K 0 6 | S 6 12 16 18 22 | C 0'}, 'aaazbbbz'),
'haka': ('Häkä', 'carbon monoxide', 'Quiet, and then not. The idea: a half-muted line creeps in on tiptoe and is easy to miss, until the same notes stand there as chords', 90, (4, 4), 'A1',
  ['h8/3:2? h8/3:2? h7/3:2? h8/3:2? h7/2:2? h8/3:2? h7/1:2? h7/2:2?^', 'h8/3:2? h8/3:2? h7/3:2? h8/3:2? h7/6:2? h8/3:2? h7/5:4?', 'h8/3:2? h8/3:2? h7/3:2? h8/3:2? h7/2:2? h8/3:2? h7/1:2? h7/2:2?^', 'h7/1:4 h7/2:4^ h7/3:4 r:4',
   'Po8/3:6!~14 Po8/4:6~14 Po8/6:4', 'Po8/3:6!~14 Po8/9:6~14 Po8/8:4', 'Po8/3:6!~14 Po8/4:6~14 Po8/10:4', 'Po8/2:8!~14 r:4 o8/6:2 o8/4:2_'], None,
  {'a': 'K 0 10 | S 8 | H 0 4 8 12', 'y': 'K 0 4 8 | S 12 13 14 15', 'b': 'K 0 6 12 | S 4 12 | C 0 6 | H 8 12', 'z': 'K 0 | S 8 12 14 | C 0'}, 'aaaybbbz'),
'loimu': ('Loimu', 'blaze', 'Fast and tuneful, on the middle strings. The idea: a tune that keeps jumping back to the note it started from, like a flame to its log, and then only its chords are left', 194, (4, 4), 'G#1',
  ['o6/4:2! o5/2:2 o5/1:2_ o6/4:2 o5/4:2 o5/2:2_ o5/1:2_ o6/4:2', 'o6/4:2! o5/2:2 o5/1:2_ o6/4:2 o5/6:4~25 o5/4:4_', 'o6/4:2! o5/2:2 o5/1:2_ o6/4:2 o5/4:2 o5/2:2_ o5/1:2_ o6/4:2', 'o6/2:4! o6/4:4^ o5/1:4 o5/2:4^',
   'Do8/2:6! Do7/5:6 Do7/4:4', 'Do8/2:6! Do7/7:6 Do7/5:4', 'Do7/0:6! Do7/2:6 Do7/4:4', 'Do7/5:4! Do7/4:4 Do7/2:4 Do6/2:4'], None,
  {'a': 'K 0 6 10 | S 4 12 | H 0 2 4 6 8 10 12 14', 'b': 'K 0 2 6 10 14 | S 4 12 | C 0 6', 'z': 'K 0 4 8 | S 4 8 12 14 | C 0'}, 'aaazbbbz'),
'louhi': ('Louhi', 'the mistress of the North', 'Seven slow steps to the bar. The idea: she comes closer by one step in every bar, and never from where one looks', 120, (7, 4), 'C#1',
  ['Po0:6!~14 m0:2 Po3:4 Po1:4 m0:2*2 o6:4~25 o5:4_', 'Po0:6!~14 m0:2 Po3:4 Po5:4 m0:2*2 o8:4~25 o6:4_', 'Po0:6!~14 m0:2 Po3:4 Po1:4 m0:2*2 o11:4~25 o8:4', 'Po6:8!~14 Po5:8~14 Po3:4 Po1:4 r:4',
   'm0:2!*3 o7/2:2 m0:2*3 o7/3:2 m0:2*3 o7/5:2 o7/3:4~20', 'm0:2!*3 o7/2:2 m0:2*3 o7/3:2 m0:2*3 o7/7:2 o7/5:4~20', 'm0:2!*3 o7/2:2 m0:2*3 o7/3:2 m0:2*3 o7/8:2 o7/7:4_~20', 'Po8:8!~14 Po6:8~14 r:4 m0:2*2 o3:2 o1:2_'], None,
  {'a': 'K 0 6 12 16 | S 8 20 | H 0 4 8 12 16 20 24', 'b': 'K 0 8 16 20 | S 8 24 | C 0 8 | H 12 16 20', 'c': 'K 0 4 8 12 16 20 | S 6 14 22 | H 0 4 8 12 16 20 24', 'z': 'K 0 8 | S 16 20 24 26 | C 0 8'}, 'aaabcccz'),
'uurre': ('Uurre', 'groove', 'A strut with more holes than notes. The idea: the dead strokes are the riff, and the notes only say where they are', 104, (4, 4), 'F#1',
  ['o8/0:2! x8/0:1 x8/0:1 r:1 o8/3:1 r:2 o8/0:1 x8/0:1 o8/5:2 o8/3:2 x8/0:2', "o8/0:2! x8/0:1 x8/0:1 r:1 o8/3:1 r:2 Do8/6:2' r:1 Do8/5:2' r:1 o8/3:2", 'o8/0:2! x8/0:1 x8/0:1 r:1 o8/3:1 r:2 o8/0:1 x8/0:1 o7/2:2 o8/5:2 o8/3:2', 'Do8/8:3! x8/0:1 Do8/6:3 x8/0:1 Do8/5:4 r:4',
   'Po8/0:4! r:1 o8/11:1 o8/12:2^ r:2 x8/0:1 x8/0:1 o8/10:2 o8/8:2', 'Po8/3:4! r:1 o8/11:1 o8/12:2^ r:2 x8/0:1 x8/0:1 o8/8:2 o8/6:2_', 'Po8/1:4! r:1 o8/11:1 o8/12:2^ r:2 x8/0:1 x8/0:1 o8/10:2 o8/13:2', 'Do8/6:3! x8/0:1 Do8/5:3 x8/0:1 r:4 o8/3:2 o8/1:2_'], None,
  {'a': 'K 0 5 10 | S 4 12 | H 0 2 4 6 8 10 12 14', 'b': 'K 0 3 8 10 | S 4 12 | C 0 | H 6 8 10 14', 'z': 'K 0 4 | S 4 8 12 14 | C 0'}, 'aaazbbbz'),
'hile': ('Hile', 'hoarfrost', 'Broken chords in three, for a clean guitar. The idea: the hand opens one string more in every bar, and the top one answers a step higher', 96, (3, 4), 'B1',
  ['o7/0:12! | r:2 o5/2:10 | r:4 o4/4:8 | r:6 o3/4:6 | r:8 o2/3:4', 'o6/3:12! | r:2 o4/0:10 | r:4 o3/4:8 | r:6 o2/3:6 | r:8 o1/2:4', 'o7/3:12! | r:2 o5/0:10 | r:4 o4/4:8 | r:6 o2/3:6 | r:8 o1/0:4', 'o8/3:12! | r:2 o6/0:10 | r:4 o4/2:8 | r:6 o3/2:6 | r:8 o2/2:4',
   'o7/0:12! | r:2 o5/2:10 | r:4 o2/3:8 | r:8 o1/2:4~20', 'o6/3:12! | r:2 o4/0:10 | r:4 o2/3:8 | r:8 o1/3:4~20', 'o6/0:12! | r:2 o5/2:10 | r:4 o3/0:8 | r:8 o1/5:4~20', 'o8/0:10! o7/2:2 | r:2 o6/2:8 | r:4 o4/4:6 | r:6 o3/3:4'],
  ['o3/2:12!~14', 'o4/3:12!~14', 'o3/5:12!~14', 'o3/0:12!', 'o3/2:8!~14 h3/2:4', 'o4/3:12!~14', 'o4/0:12!', 'o4/2:6! o3/1:4 o3/4:2'],
  {'a': 'K 0 | S 8 | H 0 4 8', 'b': 'K 0 6 | S 8 | H 0 2 4 6 8 10', 'z': 'K 0 | S 4 8 10 | H 0'}, 'aaaabbbz'),
# The sixth batch
'ahjo': ('Ahjo', 'forge', 'A hammer in threes over a beat in fours. The idea: the blow never falls where the foot does until the bar is nearly over, and then the iron is turned', 116, (4, 4), 'C#1',
  ['Po0:2! m0:1 m0:2 m0:1 Po0:2 m0:1 m0:2 m0:1 Po3:2 m0:2', 'Po0:2! m0:1 m0:2 m0:1 Po0:2 m0:1 m0:2 m0:1 Po5:2 Po3:2', 'Po0:2! m0:1 m0:2 m0:1 Po0:2 m0:1 m0:2 m0:1 Po6:2 m0:2', 'Po1:6! Po0:6 o3:2 o1:2_',
   'o8/2:3! m0:1 m0:2 o8/3:3 m0:1 m0:2 o8/5:2 o8/3:2', 'o8/2:3! m0:1 m0:2 o8/3:3 m0:1 m0:2 o8/8:2 o8/7:2_', 'o8/2:3! m0:1 m0:2 o8/5:3 m0:1 m0:2 o8/10:2 o8/8:2', 'Po6:6! Po5:6 Po1:4'], None,
  {'a': 'K 0 3 6 9 12 | S 4 12 | H 0 4 8 12', 'b': 'K 0 6 8 | S 4 12 | H 0 2 4 6 8 10 12 14', 'z': 'K 0 6 | S 4 10 12 14 | C 0 6'}, 'aaazbbbz'),
'hukka': ('Hukka', 'wolf', 'Punk with teeth, straight ahead. The idea: two chords that snap at each other, and then the same pack in long strides over the open field', 168, (4, 4), 'F#1',
  ['Do8/0:2!*3 Do8/3:4 Do8/0:2 Do8/1:4', 'Do8/0:2!*3 Do8/3:4 o8/0:2 Do8/6:4', 'Do8/0:2!*3 Do8/3:4 Do8/0:2 Do8/1:4', 'Do8/8:4! Do8/6:4 Do8/3:4 Do8/1:4',
   'Po8/8:8!~14 Po8/6:4 Po8/3:4', 'Po8/10:8!~14 Po8/8:4 Po8/6:4', 'Po8/8:8!~14 Po8/6:4 Po8/10:4', 'Po8/3:4! Po8/1:4 r:4 o8/5:2 o8/1:2'], None,
  {'a': 'K 0 2 6 10 14 | S 4 12 | H 0 4 8 12', 'b': 'K 0 6 10 | S 4 12 | C 0 8', 'z': 'K 0 4 | S 4 8 10 12 14 | C 0'}, 'aaazbbbz'),
'riite': ('Riite', 'the first thin ice', 'Broken chords in seven eighths, for a clean guitar. The idea: the last step of every bar is missing, and the top note floats over the gap', 126, (7, 8), 'E2',
  ['o6/0:14! | r:2 o5/2:12 | r:4 o4/2:10 | r:6 o3/0:8 | r:10 o1/0:4', 'o5/3:14! | r:2 o4/2:12 | r:4 o3/0:10 | r:6 o2/1:8 | r:10 o1/0:4', 'o7/3:14! | r:2 o5/0:12 | r:4 o4/4:10 | r:6 o3/2:8 | r:10 o1/2:4', 'o7/0:14! | r:2 o5/2:12 | r:4 o4/4:10 | r:6 o3/4:8 | r:10 o2/3:4',
   'o6/0:14! | r:2 o5/2:12 | r:4 o3/0:10 | r:8 o1/3:6~20', 'o5/3:14! | r:2 o4/2:12 | r:4 o3/0:10 | r:8 o1/2:6~20', 'o7/3:14! | r:2 o5/0:12 | r:4 o3/2:10 | r:8 o1/5:6~20', 'o7/0:10! o7/3:4 | r:2 o5/2:8 | r:4 o4/4:6 | r:6 o3/4:4'],
  ['o4/0:14!', 'o3/3:14!~14', 'o3/5:14!~14', 'o3/2:14!~14', 'o4/0:8! h4/0:6', 'o3/3:14!~14', 'o3/5:14!~14', 'o3/2:6! o4/3:4 o4/2:4'],
  {'a': 'K 0 | S 8 | H 0 2 4 6 8 10 12', 'b': 'K 0 6 | S 8 | H 0 4 8 12', 'z': 'K 0 | S 8 10 12 | H 0 2 4'}, 'aaaabbbz'),
'tuoni': ('Tuoni', 'the river of the dead', 'Doom in six slow beats. The idea: an oar goes in, the boat glides, and the far bank comes one step nearer', 76, (6, 4), 'C#1',
  ['Po0:12!~14 Po3:8~14 Po1:4', 'Po0:12!~14 Po6:8~14 Po5:4', 'Po8:12!~14 Po6:8~14 Po5:4', 'Po3:8!~14 Po1:8~14 r:8',
   'm0:2!*2 o0:4 o8/8:8~30 o8/7:8_~30', 'm0:2!*2 o0:4 o8/10:8~30 o8/8:8~30', 'm0:2!*2 o0:4 o8/12:8~30 o8/10:8_~30', 'Po6:8!~14 Po5:8~14 r:4 o3:2 o1:2_'], None,
  {'a': 'K 0 10 20 | S 12 | C 0 | H 4 8 12 16 20', 'b': 'K 0 2 4 16 | S 8 20 | H 0 4 8 12 16 20', 'z': 'K 0 8 | S 16 20 22 | C 0 8'}, 'aaazbbbz'),
'tiera': ('Tiera', 'snow under the boot', 'A limping groove: five, five and six. The idea: a lump of snow sticks to one heel, and the walk gets used to it', 92, (4, 4), 'C#1',
  ['o0:2! x0:1 o3:2 o0:2! x0:1 o3:2 o0:2 x0:1 o5:2 o3:1', 'o0:2! x0:1 o3:2 o0:2! x0:1 o3:2 Po6:4 Po5:2', 'o0:2! x0:1 o3:2 o0:2! x0:1 o3:2 o0:2 x0:1 o8:2 o6:1_', 'Po8:3! x0:1 Po6:3 x0:1 Po5:4 r:4',
   'o8/2:2! o8/3:1 o8/5:2 o8/2:2! o8/3:1 o8/7:2 o8/2:2 o8/5:1 o8/8:3~20', 'o8/2:2! o8/3:1 o8/5:2 o8/2:2! o8/3:1 o8/7:2 Po3:4 Po1:2', 'o8/2:2! o8/3:1 o8/5:2 o8/2:2! o8/5:1 o8/8:2 o8/7:2 o8/8:1 o8/10:3~20', 'Po6:3! x0:1 Po5:3 x0:1 r:4 o3:2 o1:2_'], None,
  {'a': 'K 0 5 10 | S 8 | H 0 2 4 6 8 10 12 14', 'b': 'K 0 5 10 13 | S 4 12 | H 0 4 8 12', 'z': 'K 0 4 | S 8 12 14 15 | C 0 4'}, 'aaazbbbz'),
'manala': ('Manala', 'the world below', 'A machine room under the ground. The idea: three knocks and a hole, again and again, and something screams behind the wall', 138, (4, 4), 'C#1',
  ['m0:1!*3 r:1 m0:1*3 r:1 m0:2*2 o4/6:4*~40', 'm0:1!*3 r:1 m0:1*3 r:1 Po1:4 Po0:4', 'm0:1!*3 r:1 m0:1*3 r:1 m0:2*2 o4/9:4*~40', 'Po6:4! r:2 Po5:4 r:2 Po1:4',
   'Po0:2! r:1 m0:1 Po0:2 r:1 m0:1 Po3:2 r:1 m0:1 Po1:4', 'Po0:2! r:1 m0:1 Po0:2 r:1 m0:1 Po6:2 r:1 m0:1 Po5:4', 'Po0:2! r:1 m0:1 Po0:2 r:1 m0:1 Po8:2 r:1 m0:1 Po6:4', 'Po5:4! Po3:4 r:4 o3:2 o1:2_'], None,
  {'a': 'K 0 1 2 4 5 6 | S 8 | H 0 4 8 12', 'b': 'K 0 3 4 7 8 11 | S 4 12 | H 0 2 4 6 8 10 12 14', 'z': 'K 0 6 | S 8 12 14 | C 0 6'}, 'aaazbbbz'),
'jotos': ('Jotos', 'a trek on skis', 'Open and hopeful, chords with a tune between them. The idea: two long strides and a look at the horizon, which is a little wider every time', 96, (4, 4), 'B1',
  ['Do7/0:4! o6/2:2 o6/4:2^ o6/7:4>~20 o6/4:4_', 'Do7/5:4! o6/4:2 o6/7:2^ o6/9:4>~20 o6/7:4_', 'Do7/0:4! o6/2:2 o6/4:2^ o6/11:4>~20 o6/9:4_', 'Do7/7:6! Do7/5:6 Do7/3:4',
   'Po7/0:6!~14 Po7/0:2 Po7/5:6~14 Po7/3:2', 'Po7/0:6!~14 Po7/0:2 Po7/7:6~14 Po7/5:2', 'Po8/3:6!~14 Po8/3:2 Po8/10:6~14 Po8/8:2', 'Po8/5:8!~14 r:4 o8/3:2 o8/4:2^'], None,
  {'a': 'K 0 6 8 | S 4 12 | H 0 2 4 6 8 10 12 14', 'b': 'K 0 6 8 14 | S 4 12 | C 0 8 | H 4 12', 'z': 'K 0 6 | S 4 12 14 | C 0 6'}, 'aaazbbbz'),
'korpi': ('Korpi', 'the deep wood', 'A fast waltz, half a dance and half a chase. The idea: a small tune runs between the trees, and then the trees themselves begin to move', 182, (3, 4), 'E2',
  ['m6/0:2! o5/2:2 o5/3:2^ o5/2:2_ m6/0:2 o5/5:2', 'm6/0:2! o5/2:2 o5/3:2^ o5/2:2_ o6/3:4', 'm6/0:2! o5/5:2 o5/7:2^ o5/5:2 m6/0:2 o5/8:2', 'o5/7:4! o5/5:4 o5/2:4',
   'm6/0:2! o5/2:2 o5/3:2^ o5/2:2_ m6/0:2 o5/5:2', 'm6/0:2! o5/2:2 o5/3:2^ o5/2:2_ o6/3:4', 'm6/0:2! o5/5:2 o5/7:2^ o5/5:2 m6/0:2 o5/10:2', 'Do6/7:4! Do6/5:4 Do6/3:4',
   'Po6/0:8!~14 Po6/3:4', 'Po6/8:8!~14 Po6/7:4', 'Po6/5:8!~14 Po6/3:4', 'Po6/2:8!~14 r:4', 'Po6/0:8!~14 Po6/3:4', 'Po6/8:8!~14 Po6/10:4', 'Po6/5:8!~14 Po6/7:4', 'Do6/5:4! Do6/3:4 o6/3:2 o6/2:2_'], None,
  {'a': 'K 0 4 | S 8 | H 0 2 4 6 8 10', 'b': 'K 0 2 4 6 10 | S 8 | C 0', 'z': 'K 0 | S 4 8 10 | C 0'}, 'aaazaaazbbbzbbbz'),
# The seventh batch, the last of the plan: sixty riffs in all
'vyory': ('Vyöry', 'avalanche', 'One stone, and then the mountain. The idea: the chord gets shorter in every bar and the chugs after it more, until nothing stands still', 142, (4, 4), 'C#1',
  ['Po0:12!~14 m0:1*4', 'Po5:8!~14 m0:1*8', 'Po3:4! m0:1*12', 'Po8:4! Po6:4 Po5:4 Po3:4',
   'm0:1!*4 Do8/3:4 m0:1*4 Do8/2:4', 'm0:1!*4 Do8/3:4 m0:1*4 Do8/8:4', 'm0:1!*4 Do8/7:4 m0:1*4 Do8/5:4', 'Po6:4! Po5:4 r:4 o3:2 o1:2_'], None,
  {'a': 'K 0 12 14 | S 8 | C 0 | H 4 8 12', 'b': 'K 0 1 2 3 8 9 10 11 | S 4 12 | H 0 2 4 6 8 10 12 14', 'z': 'K 0 4 | S 8 10 12 14 | C 0'}, 'aaazbbbz'),
'kontio': ('Kontio', 'bear', 'A slow swagger with slides. The idea: it looks clumsy, and then it is standing right there. Once, and only once, the light flickers', 84, (4, 4), 'F#1',
  ['o8/0:3! x8/0:1 o8/3:2 o8/5:2>~20 r:2 o8/3:2 o8/1:2_ x8/0:2', 'o8/0:3! x8/0:1 o8/3:2 o8/5:2>~20 r:2 o7/3:2 o7/5:2^ x8/0:2', 'o8/0:3! x8/0:1 o8/3:2 o8/5:2>~20 r:2 o8/8:2 o8/6:2_ x8/0:2', 'Do8/8:6! Do8/6:6 o8/3:2 o8/1:2_',
   'Po8/0:6!~14 o8/10:2 o8/8:2 o8/6:4_~25 x8/0:2', 'Po8/3:6!~14 o8/10:2 o8/11:2^ o8/10:4_~25 x8/0:2', 'Po8/0:6!~14 o8/10:2 o8/13:2 o8/11:4_~25 x8/0:2', 'Po8/5:6! Po8/3:6 o8/3:2 o8/1:2_'], None,
  {'a': 'K 0 3 6 | S 8 | H 0 2 4 6 8 10 12 14', 'b': 'K 0 6 10 | S 8 | C 0 | H 4 8 12', 'z': 'K 0 6 | S 8 12 14 | C 0 6'}, 'aaazbbbz'),
'naali': ('Naali', 'arctic fox', 'Light feet in five. The idea: the fox jumps back to the same hole after every step, and then it runs with the whole pack of chords', 168, (5, 4), 'E2',
  ['m6/0:2! o5/2:2 m6/0:2 o5/3:2 o5/5:2^ m6/0:2 o5/2:2 o4/2:4 o5/5:2', 'm6/0:2! o5/2:2 m6/0:2 o5/3:2 o5/5:2^ m6/0:2 o5/7:2 o5/5:2 o5/3:4', 'm6/0:2! o5/2:2 m6/0:2 o5/3:2 o5/5:2^ m6/0:2 o5/2:2 o4/5:4 o4/2:2', 'Do6/8:6! Do6/7:6 Do6/3:4 r:4',
   'Po6/0:6!~14 Po6/3:4 Po6/5:6~14 Po6/3:4', 'Po6/0:6!~14 Po6/3:4 Po6/8:6~14 Po6/7:4', 'Po6/0:6!~14 Po6/3:4 Po6/10:6~14 Po6/8:4', 'Do6/7:4! Do6/5:4 Do6/3:4 r:4 o6/3:2 o6/1:2_'], None,
  {'a': 'K 0 6 12 | S 8 16 | H 0 2 4 6 8 10 12 14 16 18', 'b': 'K 0 6 10 12 | S 8 16 | C 0 10', 'z': 'K 0 6 | S 12 16 18 | C 0'}, 'aaazbbbz'),
'ruska': ('Ruska', 'autumn colors', 'Broken chords in six eighths, for a clean guitar. The idea: a leaf falls. The top note comes down one step in every bar, and the last step is half a one', 84, (6, 8), 'A2',
  ['o5/0:12! | r:2 o4/2:10 | r:4 o3/5:8 | r:6 o1/5:6~20', 'o6/3:12! | r:2 o5/2:10 | r:4 o3/0:8 | r:6 o1/3:6~20 | r:8 o2/0:4', 'o6/1:12! | r:2 o5/3:10 | r:4 o4/3:8 | r:6 o1/1:6 | r:8 o2/1:4', 'o6/0:12! | r:2 o5/2:10 | r:4 o4/2:8 | r:6 o1/0:6 | r:8 o3/0:4',
   'o4/0:12! | r:2 o3/2:10 | r:4 o1/1:8 | r:6 o2/3:6~20', 'o5/3:12! | r:2 o4/2:10 | r:4 o3/2:8 | r:6 o2/1:6~20', 'o5/2:12! | r:2 o4/0:10 | r:4 o3/0:8 | r:6 o2/0:6', 'o6/0:8! o6/4:4 | r:2 o5/2:6 | r:4 o4/2:4 | r:6 o3/2:1 o3/1:5_~20'],
  ['o3/0:12!~14', 'o4/3:12!~14', 'o4/1:12!~14', 'o4/0:12!', 'o3/5:12!~14', 'o3/3:12!~14', 'o3/2:12!~14', 'o4/0:6! o4/2:2 o4/4:4'],
  {'a': 'K 0 | S 6 | H 0 2 4 6 8 10', 'b': 'K 0 4 | S 6 | H 0 4 6 10', 'z': 'K 0 | S 6 10 | H 0 2 4'}, 'aaaabbbz'),
'kaira': ('Kaira', 'ice drill', 'Nine eighths that turn. The idea: the drill takes the same turn again and again, and bites at another depth each time', 145, (9, 8), 'C#1',
  ['m0:2!*2 o3:2 m0:2*2 o5:2 m0:2 o6:4~20', 'm0:2!*2 o3:2 m0:2*2 o5:2 m0:2 o1:4~20', 'm0:2!*2 o3:2 m0:2*2 o5:2 m0:2 o8:4~20', 'Po6:6! Po5:6 Po3:6',
   'Po0:4! m0:2 Po0:4 m0:2 Po3:6~14', 'Po0:4! m0:2 Po0:4 m0:2 Po5:6~14', 'Po0:4! m0:2 Po0:4 m0:2 Po8:6~14', 'Po6:4! Po5:4 r:6 o3:2 o1:2_'], None,
  {'a': 'K 0 2 6 8 12 | S 4 10 14 | H 0 2 4 6 8 10 12 14 16', 'b': 'K 0 6 | S 12 | C 0 | H 4 6 10 12 16', 'z': 'K 0 4 | S 8 12 14 16 | C 0'}, 'aaazbbbz'),
'salama': ('Salama', 'lightning', 'Thrash with a crooked tail. The idea: four fast strokes and a crack, and then the line itself runs zigzag from string to string', 184, (4, 4), 'E2',
  ['m6/0:1!*4 Do6/3:2 m6/0:2 Do6/5:2 m6/0:2 Do6/8:4', 'm6/0:1!*4 Do6/3:2 m6/0:2 Do6/5:2 m6/0:2 Do6/1:4', 'm6/0:1!*4 Do6/3:2 m6/0:2 Do6/5:2 m6/0:2 Do6/10:4', 'Do6/7:4! Do6/6:4 Do6/5:4 Do6/3:4',
   'o5/2:2! o4/2:2 o5/3:2 o4/5:2 o5/2:2 o4/4:2 o5/3:2 o4/2:2', 'o5/2:2! o4/2:2 o5/3:2 o4/5:2 o5/5:2 o4/7:2 o5/7:2 o4/9:2', 'o5/7:2! o4/9:2 o5/5:2 o4/7:2 o5/3:2 o4/5:2 o5/2:2 o4/4:2', 'Do6/8:4! Do6/7:4 r:4 o6/3:2 o6/1:2_'], None,
  {'a': 'K 0 1 2 3 6 10 | S 4 12 | H 0 4 8 12', 'b': 'K 0 4 8 12 | S 2 6 10 14 | H 0 4 8 12', 'z': 'K 0 4 | S 4 8 10 12 14 | C 0'}, 'aaazbbbz'),
'usva': ('Usva', 'haze', 'Wide, slow chords and three quiet notes after each. The idea: something moves in the haze, and it takes the whole riff to see that it was a chord all along', 72, (4, 4), 'B1',
  ['Po7/0:8!~14 o5/2:2? o5/4:2? o5/5:4~20', 'Po7/0:8!~14 o5/2:2? o5/5:2? o5/4:4~20', 'Po7/3:8!~14 o5/4:2? o5/5:2? o5/7:4~20', 'Po8/8:8!~14 Po8/7:8~14',
   'Po7/0:4!*2 Do7/8:4 Do7/7:4', 'Po7/0:4!*2 Do7/3:4 Do7/5:4', 'Po7/0:4!*2 Do7/10:4 Do7/8:4', 'Po7/7:8!~14 r:4 o7/3:2 o7/1:2_'], None,
  {'a': 'K 0 | S 8 | H 0 4 8 12', 'b': 'K 0 4 6 | S 8 | C 0 | H 4 8 12', 'z': 'K 0 | S 8 12 14 | C 0'}, 'aaazbbbz'),
'halko': ('Halko', 'split log', 'One blow and a hole. The idea: the axe falls, nothing happens, and then the two halves drop, one high and one low', 118, (4, 4), 'F#1',
  ["Po8/0:2!' r:4 m8/0:1*2 Do8/6:3' r:1 m8/0:1*2 o8/1:2", "Po8/0:2!' r:4 m8/0:1*2 Do8/10:3' r:1 m8/0:1*2 o8/3:2", "Po8/0:2!' r:4 m8/0:1*2 Do8/11:3' r:1 m8/0:1*2 o8/1:2", 'Po8/6:4! r:4 Po8/5:4 r:4',
   'Po8/0:4! m8/0:1*2 Do7/7:6~14 m8/0:2*2', 'Po8/0:4! m8/0:1*2 Do7/5:6~14 m8/0:2 o8/3:2', 'Po8/0:4! m8/0:1*2 Do7/8:6~14 m8/0:2*2', 'm8/0:1!*4 r:4 Po8/5:4 o8/3:2 o8/1:2_'], None,
  {'a': 'K 0 6 7 | S 8 | H 0 4 8 12', 'b': 'K 0 6 7 8 14 15 | S 4 12 | C 0 8', 'z': 'K 0 8 | S 4 12 14 | C 0 8'}, 'aaazbbbz'),
'airut': ('Airut', 'herald', 'A proud gallop with a tune. The idea: the news is the same every time, the herald only stands a little taller to shout it', 136, (4, 4), 'A2',
  ['m5/0:2! m5/0:1*2 o4/2:4 m5/0:2 m5/0:1*2 o4/5:4~20', 'm5/0:2! m5/0:1*2 o4/7:4 o4/5:4 o4/3:4', 'm5/0:2! m5/0:1*2 o4/2:4 m5/0:2 m5/0:1*2 o4/9:4~20', 'Do5/3:6! Do5/5:6 Do5/7:4',
   'Po6/5:8!~14 Po6/8:4 Po6/3:4', 'Po6/1:8!~14 Po6/3:8~14', 'Po6/5:8!~14 Po6/10:4 Po6/8:4', 'Po6/1:4! Po6/3:4 r:4 o6/3:2 o5/2:2'], None,
  {'a': 'K 0 2 3 8 10 11 | S 4 12 | H 0 4 8 12', 'b': 'K 0 6 8 | S 4 12 | C 0 | H 4 8 12', 'z': 'K 0 4 | S 8 10 12 14 | C 0'}, 'aaazbbbz'),
}

SOLOS = {
'kaiho': ('Kaiho', 'longing', 'A slow, singing solo over Syvänne. The idea: a line that climbs an octave and never gets to rest on the major third', 80,
  ['r:2 o4/11:2 o3/10:8!~45 o3/7:2_ o3/6:2', 'o3/11:6!+200~45 o3/10:2 o3/7:8~40', 'r:2 o3/10:2 o3/11:2^ o2/9:6!~45 o2/10:2^ o2/9:2_', 'o2/12:4!+100~40 o2/10:4 o2/9:4 o2/7:2_ o2/6:2_',
   'o1/9:10!~50 o1/10:2^ o1/9:2_ o2/10:2', 'o1/12:6!~50 o1/10:2_ o2/13:8~45', 'o1/10:4!~35 o1/13:4^~40 o1/17:4!~45 o1/16:4_~40', 'o1/16:12!+100~60% r:4']),
'viilto': ('Viilto', 'slash', 'A fast solo over Laukka, played twice through. The idea: a short cry, a breath, and a longer cry; the runs are on their way to a note that sings', 184,
  ['o2/9:1 o2/10:1^ o2/12:6!>~45 r:2 o2/10:2 o2/12:4!+200~45', 'o1/9:3! o1/11:1^ o1/12:4~40 o1/11:2_ o1/9:2_ o2/12:4~35', 'o2/10:2! o2/12:1^ o2/10:1_ o2/9:4~40 r:2 o3/11:2 o2/9:2 o2/10:2^', 'o2/12:6!+100~50 o2/10:2_ o2/9:6~45 r:2',
   'o1/12:2! o1/12:1 o1/12:1 o1/14:2> o1/16:6!>~45 o1/14:2_ o1/12:2_', 'o1/14:2! o1/14:1 o1/14:1 o1/16:2> o1/17:6!>~45 o1/16:2_ o1/14:2_', 'o1/17:2! o1/16:1_ o1/17:1^ o1/19:4!~40 o1/16:2 o1/14:1_ o1/16:1^ o1/17:4~40', 'o1/15:4!~40 o1/14:2_ o1/12:6~45% r:4',
   'r:2 o1/16:2! o1/14:1_ o1/12:1_ o2/14:2 o2/12:2 o2/14:2^ o2/12:1_ o2/10:1_ o2/9:2_', 'o2/9:2! o3/11:2 o3/13:4>~40 r:2 o3/11:1 o3/13:1^ o2/10:2 o2/12:2^', 'o1/9:4!~35 o1/11:2^ o1/12:2^ o1/14:6!+200~50 o1/12:2', 'o1/11:4!~40 o1/12:4^~40 o1/9:6_~45 r:2',
   'o1/19:4!~40 o1/16:2_ o1/17:1^ o1/16:1_ o1/14:2_ o1/16:6!>~45', 'o1/21:4!~40 o1/17:2_ o1/19:1^ o1/17:1_ o1/16:2_ o1/17:6!>~45', 'o1/17:2! o1/19:2^ o1/21:4!~45 o1/19:2_ o1/17:2_ o1/16:2_ o1/19:2^', 'o1/19:12!+200~60% r:4']),
'kaarre': ('Kaarre', 'curve', 'A heavy, slow solo over Lohkare. The idea: one long arc. It starts on a low note, climbs three octaves by leaps and broken chords, and falls back onto the note it began with', 66,
  ['r:4 o5/4:4!~40 o5/7:2> o4/6:2 o2/9:4!>~50', 'o1/9:7!~50 r:1 o4/5:4!~45 o4/4:2_ r:2', 'r:2 o4/6:1 o3/6:1 o2/5:1 o1/4:1 o1/9:4!>~45 o1/12:2 o1/16:4!~50', 'o1/17:4!~50 o1/14:2_ o2/14:2 o3/13:2 o4/14:2 o4/12:4_~45',
   'r:2 o2/14:2! r:2 o4/11:2 r:4 o1/19:4!+200~55', 'o1/21:4!~50 o1/15:2 o2/17:1 o2/14:1_ o3/15:2 o3/12:4_~45 r:2', 'r:2 o3/9:2 o2/12:4!+200~45 o1/16:4!>~45 o1/19:2 o1/16:2_', 'o1/17:4!~45 o2/17:4~45 o5/4:8!>~60%']),
'kipina': ('Kipinä', 'spark', 'A fast solo over Tuisku, played twice through. The idea: three quick notes strike a spark and a long one burns; the second time round it is an octave up', 176,
  ['r:4 o2/9:1! o2/10:1^ o2/9:2_ o3/11:2 o2/9:6~45', 'r:4 o2/9:1! o2/10:1^ o2/12:2 o2/9:2 o1/9:6~45', 'r:4 o1/9:1! o1/10:1^ o1/12:2 o1/10:2_ o1/9:6_~45', 'o1/10:4!~40 o1/9:4_~40 o2/10:4~40 o2/12:4+200~40',
   'o1/9:1! o1/9:1 o1/9:1 o1/9:1 o1/12:4~40 o1/9:1! o1/9:1 o1/9:1 o1/9:1 o1/12:4+200~40', 'o1/14:6!~45 o1/12:2_ o1/10:4~40 o1/9:4_~40', 'o1/9:1! o1/9:1 o1/9:1 o1/9:1 o1/12:4~40 o1/14:2 o1/15:2^ o1/14:4_~40', 'o1/10:4!~40 o1/9:4_~40 o2/10:6~45 r:2',
   'r:2 o1/16:2! o1/14:1_ o1/12:1_ o2/14:2 o1/12:2 o1/16:6>~45', 'o1/16:2! o1/17:1^ o1/16:1_ o1/14:4_~40 o1/15:4^~40 o1/14:4_~40', 'r:2 o1/16:2! o1/17:2^ o1/19:4+200~40 o1/17:2 o1/16:4_~40', 'o1/17:4!~40 o1/16:4_~40 o2/17:4~40 o2/19:4~40',
   'o1/21:2! o1/21:1 o1/21:1 o1/19:2_ o1/21:6^~45 o1/16:4~40', 'o1/17:2! o1/16:2_ o1/14:2_ o1/12:2_ o1/14:4^~40 o1/16:4^~40', 'o1/16:1! o1/16:1 o1/16:1 o1/16:1 o1/17:4~40 o1/19:1! o1/19:1 o1/19:1 o1/19:1 o1/21:4~45', 'o1/22:4!~40 o1/21:12_~60%']),
'liekki': ('Liekki', 'flame', 'A proud, singing solo over Ukkonen, played twice through. The idea: three steps up to a long note, and a breath. It keeps still where the riff has its tune, and burns an octave higher the second time', 120,
  ['r:8 o5/7:2! o5/9:2^ o5/11:4>~45', 'o2/10:10!~50 o2/9:2_ o2/10:2^ o2/12:2^', 'o2/7:8!~45 r:2 o2/10:2 o2/12:2^ o2/15:2>', 'o2/14:10!~50 r:2 o2/12:2 o2/14:2^',
   'o1/12:6!~50 o1/9:2_ o2/12:8~45', 'r:2 o2/10:2 o1/9:2 o1/12:4^~45 o1/14:6^~50', 'o1/16:8!~50 o1/14:4_~40 o2/14:4~40', 'o2/15:4!~40 o2/14:4_~40 o2/13:4_~40 o2/16:4>~45',
   'r:4 o1/12:2! o1/14:2^ o1/16:8>~50', 'o1/17:10!~55 o1/16:2_ o1/17:2^ o1/19:2^', 'o1/14:6!~45 r:2 o1/17:2 o1/19:2^ o1/22:4>~50', 'o1/21:10!~55 r:2 o2/17:2 o1/16:2',
   'o1/19:4!+200~50 o1/16:4~40 o1/12:6_~45 r:2', 'r:2 o2/14:2! o1/12:2 o1/17:4>~45 o1/19:6^~50', 'o1/21:8!~55 o1/17:4_~45 o2/19:4~45', 'o1/22:4!~45 o1/21:4_~45 o1/20:4_~45 o1/19:4_~60%']),
'hauras': ('Hauras', 'fragile', 'A quiet solo over Tykky. The idea: few notes, far apart, each one a sixth, an octave or more from the last, and the major third at the end', 76,
  ['r:4 o3/9:2? o1/12:8~45 r:2', 'o1/9:4~40 o3/6:4?~40 r:2 o2/10:2 o1/17:4>~45', 'o1/14:6~45 o2/10:2 o4/11:4?~40 r:4', 'r:2 o4/9:2? o3/12:2 o2/12:2 o1/15:6!~50 o1/14:2_',
   'o1/16:8~50 o2/14:2 o3/13:2 o4/14:4?~40', 'r:4 o1/12:4?~40 o1/21:8!>~50', 'o1/19:4~45 o2/15:4~40 o3/11:2? o4/9:2? o2/12:4+200~45', 'o2/13:6!~50 o1/11:2 o1/16:8>~60%']),
'utu': ('Utu', 'mist', 'A solo over Kajo, played twice through. The idea: long notes that a hand holds and shakes, each wider than the one before, and three times a machine puts its finger on the switch for a moment', 104,
  ['r:4 o4/9:12!~25', 'o3/7:8!~30 o3/9:2^ o3/11:6^~40', 'o2/12:10!~50 o2/10:2_ o2/8:4', 'o2/10:6!~35 r:2 o2/12:2 o2/14:6>~55',
   'o1/10:10!~30 o1/9:2_ o1/7:4', 'o1/12:10!~40 o1/10:2_ o1/14:4>~45', 'o1/15:8!~50 o1/19:8!>~65', 'o1/17:4!~40 o1/14:4_~45 o2/14:8~50',
   'o5/2:16!~35', 'o5/5:12!~45 o5/9:4>', 'o4/5:12!~45 o4/9:4>~55', 'o4/11:8!~50 o3/9:8!~55',
   'o4/9:4! o2/12:4~35 o1/10:8~50', 'o3/9:4! o1/12:4~40 o1/14:8~60', 'o1/19:8!~60 o1/22:8!>~70', 'o1/21:4!~50 o1/19:4_~55 o1/14:8>~70%']),
'kynsi': ('Kynsi', 'claw', 'A solo over Ruoska, played twice through, hard and hopeful at once. The idea: three strokes that claw at the same note, and then a leap up to one that sings. It climbs out of the pit in four throws, each higher than the last', 152,
  ['o2/14:1! o2/14:1 o2/14:2 o1/12:2 o1/16:6!>~45 o1/14:2_ o1/12:2_', 'o1/11:1! o1/11:1 o1/11:2 o1/14:2^ o1/19:6!>~45 o1/16:2_ o1/14:2_', 'o2/14:1! o2/14:1 o2/14:2 o1/12:2 o1/17:6!>~45 o1/16:2_ o1/14:2_', 'r:4 o2/9:2! o2/10:2^ o2/12:2^ o2/14:6!>~50',
   'o1/16:1!*4 o1/12:4~40 o1/17:1!*4 o1/14:4~40', 'o1/19:1!*4 o1/16:4~40 o1/15:1!*4 o1/19:4>~45', 'o1/21:8!~50 o1/19:4_~45 o1/16:4_~45', 'o1/14:2! o1/16:2^ o1/12:4_~40 r:4 o4/9:2! o4/11:2^',
   'o4/11:1! o4/11:1 o4/11:2 o3/9:2 o3/11:2^ o2/9:8!~50', 'o3/11:1! o3/11:1 o3/11:2 o2/9:2 o2/12:2^ o1/11:8!~50', 'o2/14:1! o2/14:1 o2/14:2 o1/12:2 o1/14:2^ o1/17:8!>~50', 'r:8 o1/9:2! o1/12:2^ o1/16:4>~50',
   'o1/21:1!*4 o1/17:4~45 o1/22:1!*4 o1/19:4~45', 'o1/19:1!*4 o1/16:4~45 o1/22:1!*4 o1/19:4~45', 'o1/21:6!+200~60 o1/21:2 o1/19:4_~45 o1/16:4_~45', 'o1/12:2! o1/14:2^ o1/16:2^ o1/19:2> o1/21:6!>~60 r:2']),
'katko': ('Katko', 'power cut', 'A solo over Virta, played twice through. The idea: the riff flickers and the solo burns steadily over it. Only twice does its own light go out, at the end of each half', 112,
  ['r:4 o4/11:6!~45 o3/9:2 o3/11:4^~40', 'o3/9:10!~45 o3/7:2_ o4/9:4~40', 'r:2 o3/9:2! o2/9:2 o2/10:2^ o2/12:8!>~50', 'o2/10:8!~45 o2/9:2_ o3/9:2 r:4',
   'r:4 o2/14:4!~45 r:4 o1/12:4~45', 'r:2 o1/14:2! o1/16:4^~45 r:2 o1/12:2 o1/9:4_~45', 'r:4 o2/14:2! o1/12:2 o1/17:8!>~55', 'o1/14:8!+200~55 r:8',
   'r:2 o2/14:2! o1/12:8!>~50 o1/11:2_ o1/9:2_', 'o2/12:4!~40 o2/14:4^~40 o1/14:2 o1/12:6_~45', 'o1/16:6!~50 o1/14:2_ o1/12:2_ o1/14:2^ o1/16:4^~45', 'o1/17:8!~50 o1/15:4_~45 r:4',
   'r:4 o1/21:4!~55 r:2 o1/19:2 o1/16:4_~45', 'r:4 o1/21:4!~55 r:2 o1/17:2 o1/15:4_~45', 'r:4 o1/16:2! o1/19:2 o1/22:8!>~60', 'o1/21:8!~55 o1/21:8!~60']),
'saro': ('Särö', 'crack', 'A short solo over Romu. The idea: it starts as scratches, and a note breaks out of them. When the riff holds its chord at last, the note holds too, and bends until it gives way', 126,
  ['x5/9:1! x5/9:1 r:2 x5/9:1 x5/9:1 r:2 o5/9:8!~45', 'x4/11:1! x4/11:1 r:2 o4/11:4!~45 x3/11:1 x3/11:1 r:2 o3/11:4~45', 'x3/11:1! x3/11:1 r:2 x3/11:1 x3/11:1 r:2 o2/13:8!+100~50', 'o2/12:8!~50 o2/10:4_~40 r:4',
   'o1/9:10!~50 o1/10:2^ o1/12:4^~45', 'o1/15:12!~55 o1/14:4_~45', 'o1/17:12!+200~60 o1/14:4~45', 'o1/14:2! o1/12:2_ o2/14:4~45 r:4 o2/10:2 o2/7:2_']),
'sade': ('Säde', 'ray', 'A bright, slow solo over Jotos. The idea: the riff never says whether it is happy. The first long note here does, and every one after it lies higher, up to the last', 96,
  ['r:4 o4/9:4!~40 o3/8:2 o3/11:6^~45', 'o2/9:8!~50 o2/7:2_ o3/9:2 o2/9:4~40', 'r:2 o3/11:2! o2/12:2 o1/11:6!~50 o1/9:2_ o1/7:2_', 'o1/9:6!~45 o1/7:6_~45 o2/10:4~40',
   'o4/9:2! o3/8:2 o3/11:2^ o2/12:2 o1/11:2 o1/16:6!>~50', 'o1/19:6!~55 o1/16:2_ o1/14:2_ o1/16:2^ o1/14:4_~45', 'o1/17:6!~50 o1/16:2_ o1/19:8!>~55', 'o1/23:10!~60 r:6']),
'hurme': ('Hurme', 'blood', 'A fast, angry solo over Hukka, played twice through. The idea: four quick bites and a long note, and in the middle the bites turn into broken chords that leap', 168,
  ['o2/7:1!*4 o2/10:4~40 o2/7:1!*4 o2/8:4~40', 'o2/7:1!*4 o2/10:4~40 o2/13:8!>~50', 'o2/10:1!*4 o2/12:4~40 o1/9:2 o1/10:2^ o1/12:4^~45', 'o1/14:4!>~45 o1/12:4_~40 o1/9:4_~40 o2/12:4~40',
   'o1/14:6!~50 o1/10:2_ o1/12:4^~45 o1/9:4_~45', 'o1/12:6!~50 o1/15:2^ o1/14:4_~45 o1/12:4_~45', 'o1/17:6!>~50 o1/14:2_ o1/15:4^~45 o1/19:4>~50', 'o1/17:4!~45 o1/15:4_~45 r:4 o4/9:2! o4/11:2^',
   'o3/11:3! o2/10:3 o1/9:2 o1/14:3!> o1/9:3_ o2/10:2', 'o3/11:3! o2/10:3 o1/9:2 o1/12:3!> o1/10:3_ o1/8:2_', 'o3/14:3! o2/14:3 o1/12:2 o1/17:3!> o1/14:3_ r:2', 'o1/22:4!>~45 o1/20:4_~45 o1/17:4_~45 o1/15:4_~45',
   'o1/14:1!*4 o1/17:4~45 o1/15:1!*4 o1/12:4~45', 'o1/19:1!*4 o1/15:4~45 o1/17:4!~45 o1/15:4_~45', 'o1/22:6!~55 o1/17:2_ o1/20:4>~45 o1/19:4_~50', 'o1/21:4!~50 o1/19:4_~45 o1/14:8!>~60%']),
'tuike': ('Tuike', 'twinkle', 'A slow solo over Usva. The idea: one star in the haze, then another, each a little higher, and at last a whole sky', 72,
  ['r:4 o4/9:4!~40 o3/7:2 o3/6:2_ r:4', 'r:2 o3/6:2 o3/7:4^~40 o2/7:8!~50', 'o2/10:6!~45 o2/8:2_ o2/7:2_ o3/7:6~45', 'o1/5:6!~45 o2/7:2 o1/4:8~50',
   'r:4 o1/7:4!~45 o1/10:6>~50 o1/9:2_', 'o1/7:6!~45 o2/7:2 o1/5:4 o1/7:4^~45', 'o1/14:10!>~55 o1/12:2_ o1/10:4_~45', 'o1/9:6!~50 o1/14:4>~50 o1/19:6!>+200~60%']),
'isku': ('Isku', 'strike', 'A solo over Salama, played twice through. The idea: the only tune here that leans on the half step above its root, and the only one that answers itself on two strings at once, in thirds', 184,
  ['r:4 o2/12:2! o2/13:2^ o2/12:4_~40 o2/13:4^~40', 'o2/10:4! o2/8:4_ o2/5:4 o2/6:4^~40', 'o1/12:6!~40 o1/13:2 o1/15:8>~45 | o2/13:6!~40 o2/15:2 o2/17:8>~45', 'r:8 o1/17:4!~40 o1/15:4_~45 | r:8 o2/17:8!',
   'o5/10:6!~45 o5/12:2 o5/14:8^~45', 'o4/10:4! o4/9:4_~40 o5/12:8~45', 'o5/14:2! o4/10:2 o4/9:2_ o5/12:2 o5/10:8_~45', 'o2/13:4!~40 o2/12:4_~40 r:2 o2/8:4~40 r:2',
   'o1/19:8!~50 o1/20:8^~45 | o2/20:8!~50 o2/22:8^', 'o1/15:6!~45 o1/17:6^~45 o1/13:4~40 | o2/17:6! o2/18:6^ o2/15:4', 'o1/12:4!~40 o1/13:2^ o1/15:2^ o1/17:8>~50 | o2/13:4! o2/15:2^ o2/17:2^ o2/18:8>~50', 'r:8 o1/19:4!~45 o1/15:4~45 | r:8 o2/20:4! o2/17:4',
   'o1/22:4!~45 o1/20:2_ o1/19:2_ o1/15:8>~50', 'o1/12:8!>~50 o2/13:4 o2/12:4_~40', 'o3/14:2! o3/16:2^ o2/13:2 o2/15:2^ o1/12:8!~50', 'o1/20:4!~45 o1/19:4_~45 o1/13:2 o1/12:6_~60% | o2/22:4! r:4 o2/15:2 o2/13:6_']),
'havu': ('Havu', 'evergreen', 'A solo over Kontio, half blues and half jazz. The idea: it talks in notes that the other solos leave out. It walks up by half steps, leans on the sixth and the ninth, and bends the minor third until it is nearly major', 84,
  ['r:2 o5/9:2? o5/11:1 o5/12:3^~30 r:2 o4/7:2 o4/8:1 o4/9:3^~35', 'o4/11:4!+50~40 o4/9:2 o4/7:2 o5/9:1 o5/11:1 o5/12:2^ r:4', 'r:2 o3/13:2? o3/14:1 o3/15:1^ o3/16:2^ o2/15:4!~40 o2/13:1 o2/12:3_~35', 'o2/17:6!~45 o2/15:2 o2/13:2 o2/10:2 o3/9:4~40',
   'r:2 o1/12:1 o1/13:1^ o1/14:4^+50~45 o1/12:2 o1/11:2 o1/8:4~40', 'o1/17:3!~40 o1/16:1 o1/14:2 o1/12:2 o1/9:1 o1/8:1_ o1/7:2_ o2/10:4~40', 'r:2 o1/17:6!+100~50 o1/19:2 o1/17:2 o1/15:2 o1/13:2', 'o1/14:6!~50 o1/9:2 o1/8:2 o1/7:2_ o2/10:4~40']),
'taival': ('Taival', 'the long way', 'A proud solo over Airut, played twice through. The idea: a march of few steps, and each sets off from where the last one stopped. The second time round it can see the whole valley', 136,
  ['o5/12:6!~40 o4/9:2 o4/10:8^~45', 'o4/10:6!~40 o4/9:2_ o4/7:4_~40 r:4', 'o4/9:6!~40 o4/10:2^ o4/12:8^~45', 'o3/9:6!~45 o3/7:6_~45 o3/9:4^~40',
   'o2/10:8!~50 o2/13:4>~45 o2/12:4_~45', 'o2/10:8!~50 o1/7:8~50', 'o1/8:6!~50 o1/7:2_ o1/10:4>~45 o1/8:4_~45', 'o1/5:6!~50 o1/8:2 o1/7:4_~45 r:4',
   'r:2 o1/12:2! o1/10:2_ o1/12:2^ o1/17:8!>~50', 'o1/15:4!~45 o1/12:4_~45 o1/13:6^~50 r:2', 'r:2 o1/12:2! o1/10:2_ o1/12:2^ o1/19:8!>~55', 'o1/20:6!~50 o1/17:6_~50 o1/16:4_~45',
   'o1/17:2!*2 o1/15:2_ o1/17:2^ o1/20:4>~45 o1/19:4_~45', 'o1/17:2! o1/13:2_ o2/13:4~45 o1/15:2 o1/19:2> o1/22:4>~45', 'o1/20:8!~55 o1/22:4^~50 o1/20:4_~45', 'o1/17:4!~45 o1/19:4^~50 o1/17:8_~60%']),
}

# The kill switch, bar by bar: a beat for each word, or any other equal parts of the bar. In a word - sounds and x is cut off, each as long as the others.
# A number is so many cuts, evenly. Rare, by the owner's wish (D66): a riff or solo does without unless it is about the switch.
KILL = {
'virta': ['---x --x- -x-x ----', '---x --x- -x-x ----', '---x --x- -x-x ----', '-x-x -x-x-x ---- ----', '---- -x-x ---- -x-x', '---- -x-x ---- -x-x', '---- -x-x ---- -x-x-x', '-x-x-x-x -x-x-x-x ---- ----'],
'utu': ['', '', '', '', '', '', '- - - - - - - 8', '', '', '', '', '- - - - - - 6 8', '', '', '- - - - - - 8 8', ''],
'kontio': ['', '', '', '---- ---- -x-x ----', '', '', '', ''],
'katko': ['', '', '', '', '', '', '', '-x-x -x-x-x ---- ----', '', '', '', '', '', '', '', '---- ---- -x-x -x-x-x-x'],
}

# How a hand plays them: how far its force varies, how late each sixteenth of a beat lies (ms; six of them where a beat is three eighths), and how far its time wanders (ms).
# Viima is not here: the owner marked it good as it is, so it keeps its even accents.
FEEL = {'laukka': (1.0, (0, 0, 5, 3), 2.5), 'jaanmurtaja': (1.0, (0, 14, 6, 16), 4), 'nietos': (1.1, (0, 14, 7, 18), 4), 'pyry': (1.0, (0, 0, 1, 0), 2),
        'vino': (1.35, (0, 4, 8, 4), 3.5), 'syvanne': (0.9, (0, 10, 12, 10), 7), 'naulain': (0.6, (0, 5, 2, 7), 2), 'kaiho': (1.0, (10, 16, 20, 16), 9), 'viilto': (1.0, (8, 12, 12, 10), 6),
        'railo': (1.0, (0, 6, 3, 8), 2.5), 'ahtojaa': (1.1, (0, 4, 8, 10, 14, 8), 5), 'tuisku': (1.0, (0, 0, 3, 0), 2.5), 'halla': (1.1, (0, 10, 8, 12), 6), 'lohkare': (1.0, (0, 14, 16, 16), 9),
        'hyrsky': (1.1, (0, 4, 6, 6), 3.5), 'jannite': (0.6, (0, 3, 2, 3), 2), 'tykky': (1.1, (0, 8, 10, 8), 8), 'kaarre': (1.1, (14, 20, 24, 20), 10), 'kipina': (1.0, (6, 8, 8, 7), 3),
        'hanki': (1.1, (0, 8, 6, 10), 4), 'uhku': (1.2, (0, 16, 8, 20), 5), 'jyry': (1.0, (0, 0, 3, 0), 2.5), 'kaiku': (1.2, (0, 10, 6, 12), 4), 'nuoska': (1.0, (0, 10, 10, 12), 6),
        'ukkonen': (1.0, (0, 5, 4, 6), 3.5), 'viiru': (1.1, (0, 4, 4, 6), 3), 'pohja': (1.0, (0, 14, 18, 16), 11), 'liekki': (1.2, (12, 18, 22, 16), 10), 'hauras': (1.3, (16, 22, 26, 22), 12),
        'puuska': (1.0, (0, 0, 2, 0), 2), 'kohva': (1.1, (0, 5, 6, 6), 4), 'kide': (1.2, (0, 6, 8, 10, 12, 8), 7), 'valkea': (1.0, (0, 4, 5, 6), 3.5), 'ruoska': (1.0, (0, 0, 2, 0), 2),
        'sohjo': (1.1, (0, 8, 14, 16, 20, 12), 8), 'kajo': (1.1, (0, 8, 8, 10), 6), 'kuilu': (1.0, (0, 12, 8, 14), 5), 'utu': (1.2, (14, 20, 24, 18), 11), 'kynsi': (1.2, (6, 12, 14, 10), 7),
        'virta': (1.05, (0, 6, 4, 8), 2.5), 'romu': (1.0, (0, 3, 2, 4), 2), 'tahko': (1.1, (0, 4, 8, 10, 12, 8), 5), 'haka': (1.2, (0, 10, 8, 12), 5), 'loimu': (1.1, (0, 0, 3, 0), 2.5),
        'louhi': (1.1, (0, 8, 8, 10), 6), 'uurre': (1.2, (0, 14, 6, 18), 4), 'hile': (1.2, (0, 6, 10, 8), 8), 'katko': (1.1, (4, 10, 12, 10), 6), 'saro': (1.2, (4, 10, 10, 12), 6),
        'ahjo': (1.1, (0, 5, 4, 7), 3), 'hukka': (1.1, (0, 0, 4, 0), 3), 'riite': (1.2, (0, 6, 9, 8), 7), 'tuoni': (1.0, (0, 12, 14, 14), 9), 'tiera': (1.2, (0, 13, 7, 16), 4), 'manala': (1.0, (0, 3, 2, 4), 2),
        'jotos': (1.1, (0, 8, 8, 10), 6), 'korpi': (1.1, (0, 0, 4, 0), 3), 'sade': (1.2, (12, 18, 22, 18), 10), 'hurme': (1.1, (5, 8, 9, 8), 4),
        'vyory': (1.1, (0, 4, 4, 6), 3), 'kontio': (1.25, (0, 16, 9, 20), 6), 'naali': (1.1, (0, 0, 4, 0), 3), 'ruska': (1.2, (0, 6, 10, 8, 12, 8), 8), 'kaira': (1.1, (0, 4, 5, 5), 3), 'salama': (1.0, (0, 0, 2, 0), 2),
        'usva': (1.2, (0, 10, 12, 12), 8), 'halko': (1.1, (0, 5, 4, 7), 3), 'airut': (1.1, (0, 4, 4, 5), 3), 'tuike': (1.25, (16, 22, 26, 22), 12), 'isku': (1.2, (10, 14, 16, 12), 7), 'havu': (1.3, (10, 30, 52, 38), 10), 'taival': (1.2, (10, 16, 18, 14), 7)}
OVER = {'kaiho': 'syvanne', 'viilto': 'laukka', 'kaarre': 'lohkare', 'kipina': 'tuisku', 'liekki': 'ukkonen', 'hauras': 'tykky', 'utu': 'kajo', 'kynsi': 'ruoska', 'katko': 'virta', 'saro': 'romu', 'sade': 'jotos', 'hurme': 'hukka', 'tuike': 'usva', 'isku': 'salama', 'havu': 'kontio', 'taival': 'airut'}  # the riff that is played under each solo


TOKEN = re.compile(P.TOKEN.pattern.replace("[!'", "[!?'"))  # and ? for a soft stroke


def read(bars, metre):
    """Every note of every bar: [bar, sixteenth, size, chord, touch, string, fret, marks, bend, vibrato, fall]."""
    whole, out = metre[0] * 16 // metre[1], []
    for no, text in enumerate(bars, 1):
        for voice_no, voice in enumerate(text.split('|')):  # a second voice may stop early
            at = 0
            for t in voice.split():
                t, times = (t.rsplit('*', 1) + ['1'])[:2] if re.search(r'\*\d+$', t) else (t, '1')
                for k in range(int(times)):
                    if t.startswith('r:'):
                        at += int(t[2:]); continue
                    m = TOKEN.match(t if k == 0 else t.replace('!', ''))
                    if not m: raise SystemExit(f'cannot read {t}')
                    chord, touch, string, fret, size, marks, bend, shake, fall = m.groups()
                    out.append([no, at, int(size), chord, touch, int(string or 9), int(fret), marks, bend, shake, fall])
                    at += int(size)
            if at > whole or (at < whole and voice_no == 0): raise SystemExit(f'{at} sixteenths, not {whole}: {voice}')
    return sorted(out, key=lambda n: n[:2])


def lateness(notes, feel, bpm, metre, bars, luck):
    """How many ms after its place each sixteenth of the piece is played. Picks never come closer than a hand can play them."""
    whole = metre[0] * 16 // metre[1]
    if not feel: return [0.0] * (whole * bars + 1)
    _, lay, drift = feel
    step, struck = 15000 / bpm, {(n[0] - 1) * whole + n[1] for n in notes}
    least = 96 if step > 96 else 80.5  # a long run, a short one: a little inside the limits of check_riffs.py
    late, wander, last = [], 0.0, None
    for at in range(whole * bars):
        wander = 0.8 * wander + luck.gauss(0, 0.6) * drift
        want = max(0.0, lay[at % whole % len(lay)] + wander) if at else 0.0
        if at in struck:
            if last is not None: want = max(want, late[last] + min(step * (at - last), least) - step * (at - last))
            last = at
        elif last is not None: want = late[last]
        late.append(want)
    return late + [0.0]


def said(ticks):
    """A length in beats as text. In steps of three ticks it is exact in six places, so a note ends just where the next one starts."""
    return f'{round(ticks / 3) * 3 / 960:.6f}'.rstrip('0').rstrip('.')


def bar_lines(notes, bpm, metre, luck, feel=None, late=None, kind='riff', bars=8):
    """The lines of each bar. Without a feel: accents that waver a little. With one: a hand that leans on some strokes and not on others,
    presses its palm less when it digs in, and lies behind the beat or wanders about it."""
    beats, unit = metre
    grid, whole = 16 // unit, beats * 16 // unit  # sixteenths to a beat, to a bar
    ups = 60 / bpm / 2 < 1 / 6.4                  # eighths too fast for one direction
    out, muted, run, before = [[] for _ in range(bars)], 0, 0, None
    per_ms = bpm / 60000 * unit / 4 * 960         # ticks
    middle = sum(P.GUITAR_OPEN[n[5]] + n[6] for n in notes) / len(notes) if kind == 'solo' else 0
    for i, (no, at, size, chord, touch, string, fret, marks, bend, shake, fall) in enumerate(notes):
        palm, loud = P.PALM[touch], '!' in marks
        if feel:
            deep, beat = feel[0], len(feel[1])
            slur = any(c in marks for c in '^_')
            arc = ((no - 1) % 4) / 3 - 0.5 + 0.3 * (at / whole - 0.5)
            same = [n for n in (notes[i - 1] if i else None, notes[i + 1] if i + 1 < len(notes) else None) if n and n[2] == size == 1 and n[5:7] == [string, fret]]
            run = (run + 1 if same and notes[i - 1][5:7] == [string, fret] and not loud else 1) if same and touch == 'o' else 0  # a tremolo: it leans in, draws back and swells
            if kind == 'solo':
                lean = 0.13 * (size >= 4) + 0.10 * loud - 0.11 * slur - 0.05 * (size == 1) + 0.008 * (P.GUITAR_OPEN[string] + fret - middle) + 0.05 * arc
            else:
                muted = muted + 1 if palm > 0.5 and at != before else 0 if palm <= 0.5 else muted
                lean = (0.08 if at == 0 else 0.03 if at % beat == 0 else -0.05 if at % 2 == 0 else -0.14) + 0.17 * loud + 0.07 * (palm < 0.5) - 0.03 * min(3, muted) + 0.10 * arc + (0.045 * (run - 4.5) if run > 1 else 0)
            accent = min(0.95, max(0.3, 0.57 + deep * (lean - 0.28 * ('?' in marks) + luck.gauss(0, 0.045))))
            if kind == 'bass': palm = min(0.75, max(0, (0.5 if palm else 0.06) - 0.7 * deep * (accent - 0.5) + luck.gauss(0, 0.04)))
            elif palm > 0.5 and touch != 'x': palm = min(1, max(0.5, palm - 0.13 - 0.75 * deep * (accent - 0.52) - 0.08 * arc + luck.gauss(0, 0.04)))
            elif palm: palm = min(0.9, max(0.15, palm - 0.5 * deep * (accent - 0.57) + luck.gauss(0, 0.03)))
            elif kind == 'riff' and run: palm = min(0.45, max(0, 0.16 - 1.1 * deep * (accent - 0.55)))  # the amp evens out force, not the palm
            if kind == 'riff' and palm: # in a MIDI file the force says how light the palm is, so a light one is not struck too softly
                palm = 0 if palm < 0.08 else round(palm * 127) / 127
                needs = 0.85 - 0.45 * palm
                accent = max(accent, (0.5 + 0.5 * needs) / 1.11 * 2 - 1 + 0.02 * {'P': 2, 'D': 1}.get(chord, 0))  # the thin strings of a chord get less
                if needs - 0.02 < accent < needs + 0.005: accent = needs + 0.01
            before = at
        else:
            accent = 0.53 + 0.03 * (at % 4 == 0) + 0.11 * loud + luck.uniform(-0.03, 0.03)
        slot = (no - 1) * whole + at
        step = 3 * unit // 4  # see said(); and a MIDI file knows only every second tick of an eighth
        start = at * 960 // grid + round(late[slot] * per_ms / step) * step
        end = (at + size) * 960 // grid + round(late[slot + size] * per_ms / step) * step if slot + size < len(late) - 1 else whole * 960 // grid
        length = (end - start) * (0.6 if "'" in marks else 1)
        if feel and palm > 0.5 and kind == 'riff': length -= luck.uniform(0, min(0.14 * length, 25 * per_ms))
        words = [P.MARK[c] for c in marks if c in P.MARK] or (['dead'] if touch == 'x' else [])
        if bend:
            place_in = min(1, size / 4 * 60 / bpm / 0.55) * bpm / 60 * (4 / grid if unit == 8 else 1)
            words += [f'bend={bend}', f'wait={0.1 * place_in:.3f}', f'over={0.24 * place_in:.3f}']
        for up, more in [(0, 0), (-1, 2), (-2, 2)][:{'P': 3, 'D': 2}.get(chord, 1)]:
            held = words + [f'vibrato={shake}'] * bool(shake and fret + more) + ['fall=300'] * bool(fall)
            place = f'{no}.{start // 960 + 1}.{start % 960}'
            out[no - 1].append(f"{place:<10} {string + up} {fret + more:<2} {'u' if at % 2 or (ups and at % 4 == 2) else 'd'} {round(palm, 3 if feel else 2):<4g} {said(length):<5} {accent + 0.02 * up:.2f} {' '.join(held)}".rstrip())
    return out


def lifted(bars, bpm, metre):
    """A finger that has to jump to another string, further than the hand reaches, lifts 50 ms before the next stroke.
    Within one chord an open string counts as well: in another key it is a fret."""
    lift = 0.05 * bpm / 60 * metre[1] / 4
    def at(w): bar, beat, tick = map(int, w[0].split('.')); return ((bar - 1) * metre[0] + beat - 1) * 960 + tick
    words = [[line.split() for line in bar] for bar in bars]
    notes = [w for bar in words for w in bar]
    for bar, lines in enumerate(words):
        for no, w in enumerate(lines):
            end = at(w) + round(float(w[5]) * 960)
            then = [n for n in notes if abs(at(n) - end) <= 1]
            own = next((k for k, n in enumerate(then) if n[1] == w[1]), 0)  # struck again, but after these strings of the same chord
            if any(abs(int(n[2]) - int(w[2])) > 5 and (k < own or n[1] != w[1] and int(w[2]) and int(n[2])) for k, n in enumerate(then)):
                bars[bar][no] = bars[bar][no].replace(f' {w[4]:<4} {w[5]:<5} ', f' {w[4]:<4} {said((float(w[5]) - lift) * 960):<5} ', 1)
    return bars


def killed(file, bars, metre):
    """Adds the kill switch to the lines of each bar. Cuts that touch are one."""
    for no, text in enumerate(KILL.get(file, [])):
        cuts, words = [], text.split()
        for i, word in enumerate(words):
            if word.isdigit(): word = '-x' * int(word)
            size = metre[0] * 960 / len(words) / len(word)
            for k, c in enumerate(word):
                if c not in '-x': raise SystemExit(f'cannot read {word}')
                at = i * metre[0] * 960 / len(words) + k * size
                if c == 'x' and cuts and abs(cuts[-1][1] - at) < 1e-6: cuts[-1][1] = at + size
                elif c == 'x': cuts.append([at, at + size])
        bars[no] = bars[no] + [f'{no + 1}.{round(a) // 960 + 1}.{round(a) % 960} kill {said(b - a)}' for a, b in cuts]
    return bars


def under(lines, feel=None, luck=None, second=1.0):
    """The lowest note of every stroke, down where a bass lives. A bass is as loud soft as hard, because its rig evens it out: so with a
    feel the palm and the dead notes between carry the dynamics, and a long note moves. `second` is a second in beats."""
    lowest = {}
    for line in lines:
        w = line.split(); midi = P.GUITAR_OPEN[int(w[1])] + int(w[2])
        if w[0] not in lowest or midi < lowest[w[0]][0]: lowest[w[0]] = (midi, w)
    out = []
    for at, (midi, w) in lowest.items():
        while midi > 36: midi -= 12
        string = min((x for x in P.BASS_OPEN if P.BASS_OPEN[x] <= midi), key=lambda x: (midi - P.BASS_OPEN[x] > 5, midi - P.BASS_OPEN[x] if x < 5 else 0, x))
        if feel:
            accent = min(0.95, max(0.2, float(w[6]) + luck.gauss(0, 0.05)))
            palm = min(0.75, max(0, (0.45 if float(w[4]) > 0.3 else 0.08) - 0.7 * feel[0] * (accent - 0.5) + luck.gauss(0, 0.04)))
            ghost = 'dead' in w or (w[3] == 'u' and float(w[4]) > 0.5 and accent < 0.5 and luck.random() < 0.3 * feel[0])
            words = 'dead' if ghost else 'vibrato=16' if float(w[5]) > 1.2 * second and midi not in P.BASS_OPEN.values() else ''
            out.append(f"{at:<10} {string} {midi - P.BASS_OPEN[string]:<2} {w[3]} {round(palm, 2):<4g} {w[5]:<5} {accent:.2f} {words}".rstrip())
            continue
        out.append(f"{at:<10} {string} {midi - P.BASS_OPEN[string]:<2} {w[3]} {0.3 if float(w[4]) > 0.3 else 0.1:<4} {w[5]:<5} {w[6]} {'dead' if 'dead' in w else ''}".rstrip())
    return out


def write(folder, file, head, bars):
    text = head + [''] + [SAY if folder != 'drums' else '# position piece accent']
    for no, bar in enumerate(bars, 1): text += [f'# Bar {no}'] + bar
    (ROOT / 'content' / folder / f"{file}.{'drums' if folder == 'drums' else 'riff'}").write_text('\n'.join(text) + '\n')


def main():
    def head(about, name, kind, bpm, metre, bars, root):
        return [f'# {about} Written by tools/riffs/make_library.py', 'format: 1', f'name: {name}', f'type: {kind}'] + ([f'bpm: {bpm}'] if kind != 'drums' else []) + \
               [f'meter: {metre[0]}/{metre[1]}', f'bars: {bars}'] + (['tuning: standard', f'root: {root}'] if kind != 'drums' else [])
    for file, (name, english, about, bpm, metre, root, bars, bass, beat, order) in RIFFS.items():
        luck, feel, notes = random.Random(file), FEEL.get(file), read(bars, metre)
        late = lateness(notes, feel, bpm, metre, len(bars), luck)
        lines = lifted(bar_lines(notes, bpm, metre, luck, feel, late, 'riff', len(bars)), bpm, metre)
        low = bar_lines(read(bass, metre), bpm, metre, luck, feel, late, 'bass', len(bars)) if bass else [under(x, feel, luck, bpm / 60 * metre[1] / 4) for x in lines]
        write('riffs', file, head(f'{name}, "{english}". {about}. Original.', name, 'riff', bpm, metre, len(bars), root), killed(file, lines, metre))
        write('bass', file, head(f'The bass under {name}{", a line of its own" if bass else ""}. Original.', f'{name} bass', 'bass', bpm, metre, len(bars), root), low)
        grid, drums = 16 // metre[1], []
        for no, which in enumerate(order, 1):
            hits = []
            for part in beat[which].split('|'):
                key, *at = part.split()
                piece, level = {'K': ('kick', 0.7), 'S': ('snare', 0.9), 'H': ('hat', 0.6), 'C': ('crash', 0.7)}[key]
                hits += [(int(a), piece, level) for a in at]
            if feel: # a drummer: the quick second kick is softer, hats lean on the beat
                kicks = {a for a, piece, _ in hits if piece == 'kick'}
                hits = [(a, piece, round(min(1, level + luck.gauss(0, 0.03) - 0.12 * (piece == 'kick' and a - 1 in kicks) - 0.12 * (piece == 'hat' and a % len(feel[1]) != 0) - 0.15 * (piece == 'snare' and a % len(feel[1]) != 0)), 2)) for a, piece, level in hits]
            drums.append([f'{no}.{a // grid + 1}.{a % grid * 960 // grid:<6} {piece:<5} {level}' for a, piece, level in sorted(hits)])
        write('drums', file, head(f'The beat for {name}.', f'{name} drums', 'drums', bpm, metre, len(bars), root), drums)
    for file, (name, english, about, bpm, bars) in SOLOS.items():
        luck, feel, notes = random.Random(file), FEEL.get(file), read(bars, (4, 4))
        # The solo's own bass line is the riff's, as often as the riff goes round under the solo.
        under_it = [x.split('\n') for x in re.split(r'# Bar \d+\n', (ROOT / 'content/bass' / f'{OVER[file]}.riff').read_text())[1:]]
        long = [[re.sub(r'^\d+', str(no), x) for x in under_it[(no - 1) % len(under_it)] if x] for no in range(1, len(bars) + 1)]
        write('chords', f'{file}-bass', head(f'The bass under {name}: the one of {RIFFS[OVER[file]][0]}. Original.', f'{name} bass', 'bass', bpm, (4, 4), len(bars), RIFFS[OVER[file]][5]), long)
        write('solos', file, head(f'{name}, "{english}". {about}. Original.', name, 'solo', bpm, (4, 4), len(bars), RIFFS[OVER[file]][5]), killed(file, lifted(bar_lines(notes, bpm, (4, 4), luck, feel, lateness(notes, feel, bpm, (4, 4), len(bars), luck), 'solo', len(bars)), bpm, (4, 4)), (4, 4)))


if __name__ == '__main__': main()
