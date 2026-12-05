#pragma once

#include "Screen.h"

namespace rks
{

// SONG mode (SHIFT + 1): 20 songs, each a list of up to 250 steps (sequence + repeats).
// PLAY START plays the song from the first step, PLAY from the selected step.
// F4 CONVRT (song -> sequence), F5 DELETE (step), F6 INSERT (step).
// OPEN WINDOW: on Song: the Song window (name, default name, DELETE, COPY);
// on LOOP: the Loop Song window (first / last step).
class SongScreen : public FieldScreen
{
public:
    explicit SongScreen (Machine& m);
    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;
    void onOpenWindow() override;
    bool playsSong() const override { return true; }

private:
    int fSong = 0, fLoop = 0;
};

} // namespace rks
