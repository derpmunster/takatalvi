# Licences

Every dependency and every reference recording. If a licence is unclear, it is not used.

| Item | Version | Source | Licence | Use |
| --- | --- | --- | --- | --- |
| JUCE | 9.0.7 | https://github.com/juce-framework/JUCE | JUCE 9 commercial licence, free Starter tier (D19) | Plugin shells and window |
| VST 3 SDK | the copy inside JUCE 9.0.7 | https://github.com/steinbergmedia/vst3sdk | MIT (LICENSE.txt read 2026-12-29) | VST3 format |
| pluginval | 1.0.4 | https://github.com/Tracktion/pluginval | GPLv3 | Test tool only, never shipped or linked |
| Black And Blue Basses | 1.002 | https://github.com/sfzinstruments/karoryfer.black-and-blue-basses | CC0 1.0 (licence file read 2026-12-29) | Measuring only, never shipped |
| Guitar-TECHS | Zenodo 14963133, v1 | https://zenodo.org/records/14963133 | CC BY 4.0; Pedroza et al., ICASSP 2025 | Measuring only, never shipped |
| TapparSAW | commit 238310f | https://github.com/derpmunster/TapparSAW | MIT | Adapted in core/src/strings/ModelledStrings.cpp: the palm's n-squared law, the signed pickup comb, stroke-to-stroke variation, and from phase 3 the scrape's knock for every turn of the winding with its speeds, and two fingers that take turns. Ideas only in core/src/tone. Notice in the file and in LICENSE.txt; ship it with the plugin |
| EG-IPT | Zenodo 15205644 | https://zenodo.org/records/15205644 | CC BY 4.0; Fiorini, Brochec, Borg | Measuring only (tone study), never shipped |
| High-gain amplifier recordings | Zenodo 7970723 | https://zenodo.org/records/7970723 | CC BY 4.0; Miklánek, Wright, Välimäki | Measuring only (tone study), never shipped |
| Growlybass | GitHub, 2026-12-29 | https://github.com/sfzinstruments/karoryfer.growlybass | CC0 1.0 | Measuring only (tone study), never shipped |
| FL Studio SDK (Image-Line) | from the `fpsdk` 1.0.3 crate, pinned by SHA-256 | https://crates.io/crates/fpsdk | No open-source licence. **Its terms must be read before the first release** | Headers fetched at build time into git-ignored `third_party/flsdk/`, never committed. `-DTKT_BUILD_FL=OFF` builds without it |
| Wine, mingw-w64 | Ubuntu packages | https://www.winehq.org, https://www.mingw-w64.org | LGPL 2.1; various | Test tools only, never shipped |
| Inter | 4.000, two weights, subset to Latin | https://github.com/rsms/inter | SIL Open Font License 1.1 (`ui/fonts/Inter-LICENSE.txt`) | The window's typeface, compiled in. Ship the licence file with the plugin |
