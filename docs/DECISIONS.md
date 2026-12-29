# Decisions

D1 to D11 are in `docs/PROMPT.md`. Later ones go here.

| ID | Date | Decision | Why |
| --- | --- | --- | --- |
| D12 | 2026-12-29 | Pins: JUCE 9.0.7, pluginval 1.0.4 | Newest stable tags on their repositories that day. JUCE carries its own VST 3 SDK copy. |
| D13 | 2026-12-29 | CLAP is not built yet | D2 makes it optional, and VST3 and AU come first. |
| D14 | 2026-12-29 | Engine samples are `float` buffers with `double` state where low frequencies need it | 23 Hz filters lose precision in float at 192 kHz. |
| D15 | 2026-12-29 | All randomness comes from a seeded generator in the engine | The renderer has to be repeatable, and takes have to differ. |
