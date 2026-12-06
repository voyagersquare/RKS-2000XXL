#pragma once

#include "Screen.h"

namespace rks
{

// MISC mode (SHIFT + 2): PUNCH [F1] (auto punch in / out), TRANS [F2] (transpose of the MIDI
// tracks, FIX makes it permanent), 2ndSEQ [F3] (a second sequence that plays along).
class MiscScreen : public FieldScreen
{
public:
    enum class Page { punch, trans, second };
    MiscScreen (Machine& m, Page p);
    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;

private:
    void addTimeFields (int64_t& target, int x, int y, bool isIn);
    Page page;
};

// OTHER mode (SHIFT + 8): OTHERS [F1] (tap averaging, LCD contrast), INIT [F2] (all parameters
// back to their defaults), VER. [F3] (version).
class OtherScreen : public FieldScreen
{
public:
    enum class Page { others, init, ver };
    OtherScreen (Machine& m, Page p);
    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;

private:
    Page page;
};

} // namespace rks
