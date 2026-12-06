#pragma once

#include "Screen.h"

namespace rks
{

// MAIN screen windows (OPEN WINDOW):
//   on Count:  Count / Metronome (count in, click in play / rec, rate, wait for key), F2 SOUND
//   from it:   Metronome Sound (click or a drum's pads, volume, accent / normal velocity)
std::unique_ptr<Screen> makeCountMetronomeWindow (Machine& m);
std::unique_ptr<Screen> makeMetronomeSoundWindow (Machine& m);
//   on Tsig:   Change Tsig (bars from - to get a new time signature)
//   on tempo:  Tempo Change (on / off, initial tempo, the list of tempo change events)
std::unique_ptr<Screen> makeChangeTsigWindow (Machine& m);
std::unique_ptr<Screen> makeTempoChangeWindow (Machine& m);
// ERASE (stopped): erase a track's (or all tracks') events in a time range
std::unique_ptr<Screen> makeEraseWindow (Machine& m);

} // namespace rks
