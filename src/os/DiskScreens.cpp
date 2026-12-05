#include "DiskScreens.h"
#include "Machine.h"
#include "NameScreen.h"
#include "Project.h"
#include "engine/MpcFiles.h"

namespace rks
{

juce::String LoadScreen::message;

namespace
{
const juce::StringArray viewNames { "ALL FILES", ".SND", ".PGM", ".APS", ".MID", ".ALL", ".WAV" };
const juce::StringArray soundExtensions { ".SND", ".WAV", ".AIF", ".AIFF", ".FLAC" };
int viewIndex = 0, fileIndex = 0;
juce::File rootFolder, currentFolder;

juce::AudioFormatManager& formats()
{
    static juce::AudioFormatManager f;
    static const bool registered = [] { f.registerBasicFormats(); return true; }();
    juce::ignoreUnused (registered);
    return f;
}

juce::String ext (const juce::File& f) { return f.getFileExtension().toUpperCase(); }
bool isSoundFile (const juce::File& f) { return soundExtensions.contains (ext (f)); }

juce::String sizeText (juce::int64 bytes)
{
    if (bytes < 1024) return juce::String (bytes) + " B";
    if (bytes < 1024 * 1024) return juce::String ((bytes + 1023) / 1024) + " kB";
    return juce::String (bytes / (1024.0 * 1024.0), 1) + " MB";
}

std::optional<Sample> readSoundFile (const juce::File& f)
{
    if (ext (f) == ".SND")
    {
        juce::MemoryBlock data;
        if (! f.loadFileAsData (data))
            return std::nullopt;
        auto s = mpcfile::readSnd (data);
        if (s && s->name.isEmpty())
            s->name = f.getFileNameWithoutExtension().substring (0, 16);
        return s;
    }
    return Sampler::loadFile (f, formats());
}

bool sameName (const juce::String& a, const juce::String& b)
{
    return mpcfile::akaiName (a).trimEnd().equalsIgnoreCase (mpcfile::akaiName (b).trimEnd());
}

// a sound a program names: the one in memory with that name, or its .SND / .WAV file in `dir`
int soundByName (Sampler& smp, const juce::File& dir, const juce::String& name, bool replace, juce::StringArray& missing)
{
    int inMemory = -1;
    for (int i = 0; i < smp.getNumSounds(); ++i)
        if (auto s = smp.getSound (i); s != nullptr && sameName (s->name, name))
        {
            inMemory = i;
            break;
        }
    if (inMemory >= 0 && ! replace)
        return inMemory;

    juce::File found;
    for (const auto& e : { juce::String (".SND"), juce::String (".WAV") })
    {
        const auto want = mpcfile::fileName (name, e);
        for (const auto& f : dir.findChildFiles (juce::File::findFiles, false, "*"))
            if (f.getFileName().equalsIgnoreCase (want))
            {
                found = f;
                break;
            }
        if (found != juce::File())
            break;
    }
    auto s = found != juce::File() ? readSoundFile (found) : std::nullopt;
    if (! s)
    {
        if (inMemory < 0)
            missing.addIfNotAlreadyThere (name);
        return inMemory;
    }
    s->name = name.substring (0, 16);
    if (inMemory >= 0)
    {
        smp.setSound (inMemory, std::make_shared<const Sample> (std::move (*s)));
        return inMemory;
    }
    const int idx = smp.addSound (std::move (*s));
    if (idx < 0)
        missing.addIfNotAlreadyThere (name);
    return idx;
}

std::vector<int> loadSoundsByName (Sampler& smp, const juce::File& dir, const juce::StringArray& names, bool replace,
                                   juce::StringArray& missing)
{
    std::vector<int> map;
    for (const auto& n : names)
        map.push_back (soundByName (smp, dir, n, replace, missing));
    return map;
}

juce::String missingText (const juce::StringArray& missing)
{
    return missing.isEmpty() ? juce::String() : " (nema: " + missing.joinIntoString (", ") + ")";
}

juce::String seqText (Sequencer& sq, int i)
{
    const auto& s = sq.sequences[(size_t) i];
    return juce::String (i + 1).paddedLeft ('0', 2) + "-" + (s.used ? s.name : juce::String ("(unused)"));
}

bool writeFile (const juce::File& f, const juce::MemoryBlock& data)
{
    return data.getSize() > 0 && f.replaceWithData (data.getData(), data.getSize());
}

// ---------------------------------------------------------------- windows
class DiskWindow : public FieldScreen
{
public:
    DiskWindow (Machine& m, juce::String t) : FieldScreen (m), title (std::move (t)) {}
    using FieldScreen::fields;
    using FieldScreen::focus;
    void draw (LcdScreen& lcd) override
    {
        FieldScreen::draw (lcd);
        for (int i = 0; i < lines.size(); ++i)
            lcd.text (6, 10 + 10 * (fieldRows + i), lines[i]);
        lcd.vline (0, 0, 49);
        lcd.vline (247, 0, 49);
        lcd.fillRect (0, 50, 248, 10, false);
        drawSoftKeys (lcd, keys);
    }
    void onFunction (int f) override
    {
        if (f == 3 && keys[2].isNotEmpty() && onF3) onF3();
        else if (f == 4 && keys[3].isNotEmpty()) cancel();
        else if (f == 5 && keys[4].isNotEmpty() && doIt) doIt();
    }

    std::array<juce::String, 6> keys { "", "", "", "CANCEL", "DO IT", "" };
    juce::StringArray lines;     // text under the fields
    int fieldRows = 0;
    std::function<void()> doIt, onF3, onCancel;

protected:
    void drawBackground (LcdScreen& lcd) override
    {
        lcd.fillRect (0, 0, 248, 50, false);
        lcd.fillRect (0, 0, 248, 9, true);
        lcd.text ((248 - title.length() * LcdScreen::charW) / 2, 0, title, true);
    }
    void cancel()
    {
        if (onCancel) onCancel();
        machine.closeWindow();
    }
    juce::String title;
};

void finish (Machine& m, const juce::String& msg)
{
    LoadScreen::message = msg;
    m.closeWindow();
    m.requestRedraw();
}

// .SND / .WAV: the sound is loaded, then KEEP or CANCEL (and assign it to a note)
std::unique_ptr<Screen> loadSoundWindow (Machine& m, const juce::File& f)
{
    auto s = readSoundFile (f);
    if (! s)
    {
        LoadScreen::message = "Ne mogu procitati " + f.getFileName();
        return nullptr;
    }
    auto& smp = m.sampler;
    const int idx = smp.addSound (std::move (*s));
    if (idx < 0)
    {
        LoadScreen::message = "Memorija za zvukove je puna (256)";
        return nullptr;
    }
    auto w = std::make_unique<DiskWindow> (m, "Load a Sound");
    auto note = std::make_shared<int> (noteOff_);
    auto* win = w.get();
    FieldScreen::Field name;
    name.label = "File:"; name.x = 6; name.y = 10; name.width = 21; name.selectable = false;
    name.text = [f] { return f.getFileName(); };
    win->keys = { "", "", "PLAY", "CANCEL", "KEEP", "" };
    FieldScreen::Field n;
    n.label = "Assign to note:"; n.x = 6; n.y = 20; n.width = 6;
    n.text = [note, &m] { return *note < firstDrumNote ? juce::String ("--/OFF") : m.noteLabel (*note); };
    n.wheel = [note] (int st) { *note = juce::jlimit (noteOff_, firstDrumNote + numDrumNotes - 1, *note + st); };
    w->fieldRows = 2;
    win->fields.push_back (name);
    win->fields.push_back (n);
    win->focus = 1;
    const auto snd = smp.getSound (idx);
    w->lines.add ((snd->isStereo() ? "STEREO " : "MONO ") + juce::String (snd->sampleRate / 1000.0, 1) + "kHz "
                  + juce::String (snd->numFrames() / snd->sampleRate, 2) + "s");
    w->onF3 = [&m, idx] { m.sampler.preview (m.sampler.getSound (idx)); };
    w->onCancel = [&m, idx] { m.sampler.stopPreview(); m.sampler.deleteSound (idx); LoadScreen::message = "Zvuk nije zadrzan"; };
    w->doIt = [&m, idx, note]
    {
        auto& pg = m.sampler.getProgram (m.sampler.drumProgram (m.track().drum));
        if (auto* np = pg.forNote (*note))
            np->sampleIndex = idx;
        finish (m, "Ucitan zvuk: " + m.sampler.getSound (idx)->name);
    };
    return w;
}

std::unique_ptr<Screen> loadProgramWindow (Machine& m, const juce::File& f)
{
    auto w = std::make_unique<DiskWindow> (m, "Load a Program");
    auto target = std::make_shared<int> (-1);     // -1 = new program
    auto replace = std::make_shared<int> (0);
    auto& smp = m.sampler;
    FieldScreen::Field file;
    file.label = "File:"; file.x = 6; file.y = 10; file.width = 21; file.selectable = false;
    file.text = [f] { return f.getFileName(); };
    FieldScreen::Field into;
    into.label = "Load into:"; into.x = 6; into.y = 20; into.width = 19;
    into.text = [target, &smp]
    {
        return *target < 0 ? juce::String ("NEW PROGRAM")
                           : juce::String (*target + 1).paddedLeft (' ', 2) + "-" + smp.getProgram (*target).name;
    };
    into.wheel = [target, &smp] (int st) { *target = juce::jlimit (-1, smp.getNumPrograms() - 1, *target + st); };
    FieldScreen::Field rep;
    rep.label = "Replace same sounds:"; rep.x = 6; rep.y = 30; rep.width = 3;
    rep.text = [replace] { return *replace ? juce::String ("YES") : juce::String ("NO"); };
    rep.wheel = [replace] (int st) { *replace = st > 0; };
    w->fields = { file, into, rep };
    w->fieldRows = 3;
    w->doIt = [&m, f, target, replace]
    {
        juce::MemoryBlock data;
        f.loadFileAsData (data);
        auto& s = m.sampler;
        juce::StringArray missing;
        const auto map = loadSoundsByName (s, f.getParentDirectory(), mpcfile::pgmSoundNames (data), *replace != 0, missing);
        int p = *target;
        if (p < 0)
            p = s.addProgram ("NewPgm");
        if (p < 0)
            return finish (m, "Svih 24 programa je zauzeto");
        Program tmp;
        if (! mpcfile::readPgm (data, tmp, map))
            return finish (m, f.getFileName() + " nije PGM datoteka");
        s.getProgram (p).copyFrom (tmp);
        s.getProgram (p).resetFx();
        finish (m, "Ucitan program: " + tmp.name + missingText (missing));
    };
    return w;
}

std::unique_ptr<Screen> loadApsWindow (Machine& m, const juce::File& f)
{
    auto w = std::make_unique<DiskWindow> (m, "Load All Programs");
    w->lines = { f.getFileName(), "Svi programi i zvukovi u memoriji", "bit ce zamijenjeni." };
    w->doIt = [&m, f]
    {
        juce::MemoryBlock data;
        f.loadFileAsData (data);
        const auto names = mpcfile::apsSoundNames (data);
        if (names.isEmpty() && data.getSize() < 4)
            return finish (m, f.getFileName() + " nije APS datoteka");
        auto& s = m.sampler;
        s.deleteAllPrograms();
        s.deleteAllSounds();
        juce::StringArray missing;
        const auto map = loadSoundsByName (s, f.getParentDirectory(), names, false, missing);
        mpcfile::ApsSettings st;
        if (! mpcfile::readAps (data, s, map, st))
            return finish (m, f.getFileName() + " nije APS datoteka");
        m.sequencer.padToInternal = st.padToInternal;
        finish (m, "Ucitano programa: " + juce::String (s.getNumPrograms()) + missingText (missing));
    };
    return w;
}

std::unique_ptr<Screen> loadSequenceWindow (Machine& m, const juce::File& f)
{
    auto w = std::make_unique<DiskWindow> (m, "Load a Sequence");
    auto target = std::make_shared<int> (m.sequencer.currentSeq);
    // the first free sequence is offered
    for (int i = 0; i < 99; ++i)
        if (! m.sequencer.sequences[(size_t) i].used) { *target = i; break; }
    FieldScreen::Field file;
    file.label = "File:"; file.x = 6; file.y = 10; file.width = 21; file.selectable = false;
    file.text = [f] { return f.getFileName(); };
    FieldScreen::Field into;
    into.label = "Load into:"; into.x = 6; into.y = 20; into.width = 19;
    into.text = [target, &m] { return seqText (m.sequencer, *target); };
    into.wheel = [target] (int st) { *target = juce::jlimit (0, 98, *target + st); };
    w->fields = { file, into };
    w->fieldRows = 2;
    w->doIt = [&m, f, target]
    {
        juce::MemoryBlock data;
        f.loadFileAsData (data);
        Sequence s;
        if (! mpcfile::readMid (data, s))
            return finish (m, f.getFileName() + " nije MIDI datoteka");
        if (s.name == "Sequence")
            s.name = f.getFileNameWithoutExtension().substring (0, 16);
        m.sequencer.sequences[(size_t) *target] = s;
        finish (m, "Ucitana sekvenca " + juce::String (*target + 1) + ": " + s.name);
    };
    return w;
}

std::unique_ptr<Screen> loadAllWindow (Machine& m, const juce::File& f)
{
    auto w = std::make_unique<DiskWindow> (m, "Load All Sequences");
    w->lines = { f.getFileName(), "Sve sekvence u memoriji", "bit ce zamijenjene." };
    w->doIt = [&m, f]
    {
        juce::MemoryBlock data;
        f.loadFileAsData (data);
        auto seqs = std::make_unique<std::array<Sequence, 99>>();
        if (! mpcfile::readAll (data, *seqs))
            return finish (m, f.getFileName() + " nije ALL datoteka");
        m.sequencer.sequences = *seqs;
        int n = 0;
        for (auto& s : *seqs) n += s.used ? 1 : 0;
        finish (m, "Ucitano sekvenci: " + juce::String (n));
    };
    return w;
}
} // namespace

// ================================================================ disk folder
namespace disk
{
juce::File root()
{
    if (rootFolder == juce::File())
        rootFolder = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("RKS-2000XXL").getChildFile ("DISK");
    if (! rootFolder.isDirectory())
        rootFolder.createDirectory();
    return rootFolder;
}

void setRoot (const juce::File& folder)
{
    rootFolder = folder;
    currentFolder = folder;
    fileIndex = 0;
}

juce::File currentDirectory()
{
    const auto r = root();
    if (! currentFolder.isDirectory() || ! (currentFolder == r || currentFolder.isAChildOf (r)))
        currentFolder = r;
    return currentFolder;
}
} // namespace disk

// ================================================================ LOAD
LoadScreen::LoadScreen (Machine& m) : FieldScreen (m)
{
    Field view;
    view.label = "View:"; view.x = 0; view.y = 10; view.width = 9;
    view.text = [] { return viewNames[viewIndex]; };
    view.wheel = [this] (int st) { viewIndex = juce::jlimit (0, viewNames.size() - 1, viewIndex + st); fileIndex = 0; refresh(); };
    fields.push_back (view);
    Field file;
    file.label = "File:"; file.x = 0; file.y = 20; file.width = 20;
    file.text = [this]
    {
        if (entries.isEmpty()) return juce::String ("(nema datoteka)");
        const auto& f = entries[fileIndex];
        if (f == disk::currentDirectory().getParentDirectory()) return juce::String ("\\.. (gore)");
        return f.isDirectory() ? "\\" + f.getFileName() : f.getFileName();
    };
    file.wheel = [this] (int st) { fileIndex = juce::jlimit (0, juce::jmax (0, entries.size() - 1), fileIndex + st); };
    fields.push_back (file);
    focus = 1;
    refresh();
}

void LoadScreen::refresh()
{
    entries.clear();
    const auto dir = disk::currentDirectory();
    if (dir != disk::root())
        entries.add (dir.getParentDirectory());
    auto folders = dir.findChildFiles (juce::File::findDirectories, false, "*");
    auto files = dir.findChildFiles (juce::File::findFiles, false, "*");
    folders.sort();
    files.sort();
    entries.addArray (folders);
    for (const auto& f : files)
    {
        const auto e = ext (f);
        const bool known = isSoundFile (f) || e == ".PGM" || e == ".APS" || e == ".MID" || e == ".ALL";
        if (viewIndex == 0 ? known : e == viewNames[viewIndex])
            entries.add (f);
    }
    fileIndex = juce::jlimit (0, juce::jmax (0, entries.size() - 1), fileIndex);
}

void LoadScreen::draw (LcdScreen& lcd)
{
    FieldScreen::draw (lcd);
    const auto dir = disk::currentDirectory();
    const auto rel = dir == disk::root() ? juce::String ("\\") : "\\" + dir.getRelativePathFrom (disk::root());
    lcd.text (0, 0, ("Directory:" + rel).substring (0, 41));
    lcd.text (126, 10, "Files:" + juce::String (entries.size()));
    if (entries.size() > 0)
    {
        const auto& f = entries[fileIndex];
        lcd.text (0, 30, f.isDirectory() ? juce::String ("<DIR>  OPEN WINDOW = otvori")
                                         : "Size:" + sizeText (f.getSize()));
    }
    lcd.text (0, 40, message.substring (0, 41));
    lcd.fillRect (0, 50, 248, 10, false);
    drawSoftKeys (lcd, { "DISK", "", "", "PLAY", "", "DO IT" });
}

void LoadScreen::open()
{
    if (entries.isEmpty())
        return;
    const auto f = entries[fileIndex];
    if (f.isDirectory())
    {
        currentFolder = f;
        fileIndex = 0;
        refresh();
        machine.requestRedraw();
        return;
    }
    message.clear();
    const auto e = ext (f);
    std::unique_ptr<Screen> w;
    if (isSoundFile (f))   w = loadSoundWindow (machine, f);
    else if (e == ".PGM")  w = loadProgramWindow (machine, f);
    else if (e == ".APS")  w = loadApsWindow (machine, f);
    else if (e == ".MID")  w = loadSequenceWindow (machine, f);
    else if (e == ".ALL")  w = loadAllWindow (machine, f);
    if (w != nullptr)
        machine.openWindow (std::move (w));
    machine.requestRedraw();
}

void LoadScreen::onOpenWindow() { open(); }

void LoadScreen::onFunction (int f)
{
    if (f == 1)
    {
        if (machine.chooseDiskFolder)
            machine.chooseDiskFolder();
    }
    else if (f == 4 && ! entries.isEmpty() && isSoundFile (entries[fileIndex]))
    {
        if (auto s = readSoundFile (entries[fileIndex]))
            machine.sampler.preview (std::make_shared<const Sample> (std::move (*s)));
    }
    else if (f == 6)
        open();
    machine.requestRedraw();
}

// ================================================================ SAVE
namespace
{
const juce::StringArray saveTypes { "SAVE A SEQUENCE (.MID)", "SAVE ALL PROGRAMS (.APS)", "SAVE A PROGRAM (.PGM)",
                                    "SAVE A SOUND (.SND)", "SAVE A SOUND (.WAV)" };
const juce::StringArray saveExt { ".MID", ".APS", ".PGM", ".SND", ".WAV" };
int saveType = 1, saveSeq = 0, savePgm = 0, saveSnd = 0;
}

SaveScreen::SaveScreen (Machine& m) : FieldScreen (m)
{
    auto& smp = machine.sampler;
    saveSeq = machine.sequencer.currentSeq;
    savePgm = juce::jlimit (0, smp.getNumPrograms() - 1, smp.drumProgram (machine.track().drum).load());
    Field type;
    type.label = "Type:"; type.x = 0; type.y = 0; type.width = 24;
    type.text = [] { return saveTypes[saveType]; };
    type.wheel = [] (int st) { saveType = juce::jlimit (0, saveTypes.size() - 1, saveType + st); };
    fields.push_back (type);

    Field item;
    item.label = ""; item.x = 0; item.y = 10; item.width = 24;
    item.text = [this, &smp]
    {
        switch (saveType)
        {
            case 0: return "Sq:" + seqText (machine.sequencer, saveSeq);
            case 1: return "Programs:" + juce::String (smp.getNumPrograms()) + " Sounds:" + juce::String (smp.getNumSounds());
            case 2: return "Pgm:" + juce::String (savePgm + 1).paddedLeft (' ', 2) + "-" + smp.getProgram (savePgm).name;
            default:
            {
                auto s = smp.getSound (saveSnd);
                return "Snd:" + (s != nullptr ? s->name : juce::String ("(none)"));
            }
        }
    };
    item.wheel = [&smp] (int st)
    {
        switch (saveType)
        {
            case 0: saveSeq = juce::jlimit (0, 98, saveSeq + st); break;
            case 2: savePgm = juce::jlimit (0, smp.getNumPrograms() - 1, savePgm + st); break;
            case 3: case 4: saveSnd = juce::jlimit (0, juce::jmax (0, smp.getNumSounds() - 1), saveSnd + st); break;
            default: break;
        }
    };
    fields.push_back (item);

    Field file;
    file.label = "File name:"; file.x = 0; file.y = 30; file.width = 16;
    file.text = [this] { return name; };
    file.wheel = [this] (int) { onPad (0, 0, 0); };
    fields.push_back (file);
    name = defaultName();
}

juce::String SaveScreen::defaultName() const
{
    auto& smp = machine.sampler;
    switch (saveType)
    {
        case 0: return machine.sequencer.sequences[(size_t) saveSeq].name;
        case 1: return "ALL_PGMS";
        case 2: return smp.getProgram (savePgm).name;
        default: { auto s = smp.getSound (saveSnd); return s != nullptr ? s->name : juce::String ("SOUND"); }
    }
}

void SaveScreen::onPad (int, int, int)
{
    if (focus != 2)
        return;
    machine.openWindow (std::make_unique<NameScreen> (machine, name, 16, [this] (const juce::String& n) { name = n; }));
}

void SaveScreen::draw (LcdScreen& lcd)
{
    // a new choice gets its own name
    const int item = saveType == 0 ? saveSeq : saveType == 2 ? savePgm : saveSnd;
    if (saveType != lastType || item != lastItem)
    {
        name = defaultName();
        lastType = saveType;
        lastItem = item;
    }
    lcd.clear();
    FieldScreen::draw (lcd);
    const auto dir = disk::currentDirectory();
    const auto rel = dir == disk::root() ? juce::String ("\\") : "\\" + dir.getRelativePathFrom (disk::root());
    lcd.text (0, 20, ("Directory:" + rel).substring (0, 41));
    lcd.text (26 * LcdScreen::charW, 30, saveExt[saveType]);
    lcd.text (0, 40, LoadScreen::message.substring (0, 41));
    lcd.fillRect (0, 50, 248, 10, false);
    drawSoftKeys (lcd, { "DISK", "", "", "", "", "DO IT" });
}

void SaveScreen::onFunction (int f)
{
    if (f == 1 && machine.chooseDiskFolder)
        machine.chooseDiskFolder();
    else if (f == 6)
        save (false);
    machine.requestRedraw();
}

void SaveScreen::save (bool overwrite)
{
    auto& smp = machine.sampler;
    auto& sq = machine.sequencer;
    const auto dir = disk::currentDirectory();
    const auto target = dir.getChildFile (mpcfile::fileName (name, saveExt[saveType]));
    if (target.exists() && ! overwrite)
    {
        auto w = std::make_unique<DiskWindow> (machine, "File Exists");
        w->lines = { target.getFileName(), "Datoteka vec postoji. Zamijeniti?" };
        w->keys = { "", "", "", "CANCEL", "REPLACE", "" };
        w->doIt = [this]
        {
            machine.closeWindow();
            save (true);
        };
        machine.openWindow (std::move (w));
        return;
    }

    auto saveSound = [&] (int index, const juce::String& ext, const juce::File& f) -> bool
    {
        auto s = smp.getSound (index);
        if (s == nullptr)
            return false;
        if (ext == ".WAV")
            return writeFile (f, project::wavData (*s, 0, s->numFrames()));
        return writeFile (f, mpcfile::writeSnd (*s));
    };
    auto soundName = [&smp] (int i) { auto s = smp.getSound (i); return s != nullptr ? s->name : juce::String(); };

    bool ok = false;
    juce::String what;
    switch (saveType)
    {
        case 0:
        {
            const auto& s = sq.sequences[(size_t) saveSeq];
            ok = s.used && writeFile (target, mpcfile::writeMid (s));
            what = s.used ? juce::String ("sekvenca") : juce::String ("prazna sekvenca se ne sprema");
            break;
        }
        case 1:
        {
            ok = true;
            for (int i = 0; i < smp.getNumSounds(); ++i)
                ok = saveSound (i, ".SND", dir.getChildFile (mpcfile::fileName (soundName (i), ".SND"))) && ok;
            mpcfile::ApsSettings st;
            st.padToInternal = sq.padToInternal;
            ok = writeFile (target, mpcfile::writeAps (smp, name, st)) && ok;
            what = "programi i " + juce::String (smp.getNumSounds()) + " zvukova";
            break;
        }
        case 2:
        {
            const auto& pg = smp.getProgram (savePgm);
            std::vector<int> used;
            for (const auto& n : pg.notes)
                if (n.sampleIndex >= 0 && std::find (used.begin(), used.end(), n.sampleIndex.load()) == used.end())
                    used.push_back (n.sampleIndex);
            ok = true;
            for (int i : used)
                ok = saveSound (i, ".SND", dir.getChildFile (mpcfile::fileName (soundName (i), ".SND"))) && ok;
            mpcfile::SliderSettings sl { sq.nvNote.load(), sq.nvParam.load(), sq.nvLow.load(), sq.nvHigh.load() };
            ok = writeFile (target, mpcfile::writePgm (pg, soundName, sl)) && ok;
            what = "program i " + juce::String ((int) used.size()) + " zvukova";
            break;
        }
        default:
            ok = saveSound (saveSnd, saveExt[saveType], target);
            what = "zvuk";
            break;
    }
    LoadScreen::message = ok ? "Spremljeno: " + target.getFileName() + " (" + what + ")"
                             : "Nije spremljeno: " + what;
    machine.requestRedraw();
}

} // namespace rks
