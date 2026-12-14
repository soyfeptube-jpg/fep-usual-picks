// FUP Installer - installs the fep's usual picks plugins it carries in its Payload folder.
// Spanish / English UI. Same app is shipped with all plugins ("FUP Installer") or with just one.
//
// Payload layout (next to the program, or inside the .app on Mac: Contents/Resources/Payload):
//   Payload/VST3/FUP <Name>.vst3      Payload/Components/FUP <Name>.component (Mac)
//   Payload/Apps/FUP <Name>.app|.exe|<no ext on Linux>
//
// Command line (for testing / automation):
//   --root <dir>      install under <dir> instead of the real system folders
//   --install-all     install everything without showing the window, then quit
//   --snapshot <png>  render the window to a PNG and quit
//   --lang es|en
#include <juce_gui_extra/juce_gui_extra.h>
#include "FupInstallerData.h"

namespace
{
using juce::File;
using juce::String;

const juce::Colour kCream { 0xfff4efe6 }, kInk { 0xff0b0c0f }, kAccent { 0xfff4efe6 };

struct PluginEntry { const char* name; const char* tagEn; const char* tagEs; juce::uint32 accent; const char* icon; int iconSize; };

const PluginEntry kPlugins[] = {
    { "Snap",   "Pitch correction",          "Afinación automática",        0xff38e8c6, FupInstallerData::snap_png,   FupInstallerData::snap_pngSize },
    { "Sculpt", "Note-by-note pitch editor", "Editor de notas una por una", 0xffffb547, FupInstallerData::sculpt_png, FupInstallerData::sculpt_pngSize },
    { "Statik", "Radio & lo-fi voice",       "Voz de radio y lo-fi",        0xff2ad4ff, FupInstallerData::statik_png, FupInstallerData::statik_pngSize },
    { "Coro",   "Choir & crowd maker",       "Coro, cancha y nenes",        0xffd8f25c, FupInstallerData::coro_png,   FupInstallerData::coro_pngSize },
    { "Swell",  "Reverse riser builder",     "Riser en reversa",            0xff7cc4ff, FupInstallerData::swell_png,  FupInstallerData::swell_pngSize },
    { "Chop",   "Tempo stutter",             "Stutter al tempo",            0xffff5470, FupInstallerData::chop_png,   FupInstallerData::chop_pngSize },
    { "Pulse",  "Tempo LFO modulator",       "LFO al tempo",                0xffb98cff, FupInstallerData::pulse_png,  FupInstallerData::pulse_pngSize },
    { "Spacio", "Lush reverb",               "Reverb",                      0xff6ff0d6, FupInstallerData::spacio_png, FupInstallerData::spacio_pngSize },
};
constexpr int kNum = (int) (sizeof (kPlugins) / sizeof (kPlugins[0]));

// ------------------------------------------------------------------ text
bool spanish = true;
String tr (const char* en, const char* es) { return String::fromUTF8 (spanish ? es : en); }

// ------------------------------------------------------------------ fonts
struct Faces
{
    juce::Typeface::Ptr logo  = juce::Typeface::createSystemTypefaceFor (FupInstallerData::ArchivoExtraBold_ttf, FupInstallerData::ArchivoExtraBold_ttfSize);
    juce::Typeface::Ptr label = juce::Typeface::createSystemTypefaceFor (FupInstallerData::ArchivoSemiBold_ttf, FupInstallerData::ArchivoSemiBold_ttfSize);
    juce::Typeface::Ptr mono  = juce::Typeface::createSystemTypefaceFor (FupInstallerData::JetBrainsMonoBold_ttf, FupInstallerData::JetBrainsMonoBold_ttfSize);
};
enum class Face { Logo, Label, Mono };
juce::Font font (Face f, float size, float kern = 0.f)
{
    static juce::SharedResourcePointer<Faces> faces;
    auto& t = f == Face::Logo ? faces->logo : f == Face::Label ? faces->label : faces->mono;
    return juce::Font (juce::FontOptions (t).withHeight (size).withKerningFactor (kern));
}

// ------------------------------------------------------------------ paths
struct Paths
{
    File payload, vst3Dir, auDir, appDir;
    bool customRoot = false;
};

File findPayload()
{
    const auto exe = File::getSpecialLocation (File::currentExecutableFile);
    for (auto c : { exe.getParentDirectory().getChildFile ("Payload"),
                    exe.getParentDirectory().getParentDirectory().getChildFile ("Resources/Payload"),   // Mac: Contents/MacOS/.. -> Contents/Resources
                    File::getSpecialLocation (File::currentApplicationFile).getChildFile ("Contents/Resources/Payload"),
                    File::getCurrentWorkingDirectory().getChildFile ("Payload") })
        if (c.isDirectory()) return c;
    return {};
}

Paths makePaths (const File& root)
{
    Paths p;
    p.payload = findPayload();
    if (root != File())
    {
        p.customRoot = true;
        p.vst3Dir = root.getChildFile ("VST3"); p.auDir = root.getChildFile ("Components"); p.appDir = root.getChildFile ("Apps");
        return p;
    }
   #if JUCE_MAC
    const auto lib = File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Library/Audio/Plug-Ins");
    p.vst3Dir = lib.getChildFile ("VST3"); p.auDir = lib.getChildFile ("Components");
    p.appDir = File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Applications");
   #elif JUCE_WINDOWS
    const auto pf = File::getSpecialLocation (File::globalApplicationsDirectory);   // C:\Program Files
    p.vst3Dir = pf.getChildFile ("Common Files").getChildFile ("VST3");
    p.appDir = pf.getChildFile ("FUP");
   #else
    p.vst3Dir = File::getSpecialLocation (File::userHomeDirectory).getChildFile (".vst3");
    p.appDir = File::getSpecialLocation (File::userHomeDirectory).getChildFile (".local/share/FUP");
   #endif
    return p;
}

String productName (int i) { return "FUP " + String (kPlugins[i].name); }
String appFileName (int i)
{
   #if JUCE_MAC
    return productName (i) + ".app";
   #elif JUCE_WINDOWS
    return productName (i) + ".exe";
   #else
    return productName (i);
   #endif
}

struct Item { File src, dst; };
std::vector<Item> itemsFor (const Paths& p, int i, bool vst3, bool au, bool app)
{
    std::vector<Item> v;
    if (vst3) { auto s = p.payload.getChildFile ("VST3").getChildFile (productName (i) + ".vst3"); if (s.exists()) v.push_back ({ s, p.vst3Dir.getChildFile (s.getFileName()) }); }
    if (au && p.auDir != File()) { auto s = p.payload.getChildFile ("Components").getChildFile (productName (i) + ".component"); if (s.exists()) v.push_back ({ s, p.auDir.getChildFile (s.getFileName()) }); }
    if (app) { auto s = p.payload.getChildFile ("Apps").getChildFile (appFileName (i)); if (s.exists()) v.push_back ({ s, p.appDir.getChildFile (s.getFileName()) }); }
    return v;
}
bool available (const Paths& p, int i) { return p.payload.getChildFile ("VST3").getChildFile (productName (i) + ".vst3").exists(); }
bool installed (const Paths& p, int i) { return p.vst3Dir.getChildFile (productName (i) + ".vst3").exists() || (p.auDir != File() && p.auDir.getChildFile (productName (i) + ".component").exists()); }

bool copyItem (const Item& it, String& err)
{
    if (it.dst.exists() && ! it.dst.deleteRecursively()) { err = it.dst.getFullPathName(); return false; }
    it.dst.getParentDirectory().createDirectory();
   #if JUCE_MAC
    juce::ChildProcess cp;
    if (! cp.start (juce::StringArray { "/usr/bin/ditto", it.src.getFullPathName(), it.dst.getFullPathName() }) ) { err = "ditto"; return false; }
    cp.waitForProcessToFinish (120000);
    if (cp.getExitCode() != 0 || ! it.dst.exists()) { err = it.dst.getFullPathName(); return false; }
    juce::ChildProcess x;
    if (x.start (juce::StringArray { "/usr/bin/xattr", "-dr", "com.apple.quarantine", it.dst.getFullPathName() })) x.waitForProcessToFinish (30000);
    return true;
   #else
    const bool ok = it.src.isDirectory() ? it.src.copyDirectoryTo (it.dst) : it.src.copyFileTo (it.dst);
    if (! ok) { err = it.dst.getFullPathName(); return false; }
    if (it.dst.existsAsFile()) it.dst.setExecutePermission (true);
    return true;
   #endif
}

void refreshAudioUnits()
{
   #if JUCE_MAC
    juce::ChildProcess k;
    if (k.start (juce::StringArray { "/usr/bin/killall", "-9", "AudioComponentRegistrar" })) k.waitForProcessToFinish (5000);
   #endif
}

// ------------------------------------------------------------------ worker
class Worker : public juce::Thread
{
public:
    Worker() : juce::Thread ("FUP install") {}
    std::vector<Item> items;
    std::vector<File> toDelete;
    std::atomic<float> progress { 0 };
    std::atomic<bool> failed { false };
    String error;
    std::function<void()> onDone;
    void run() override
    {
        const int total = (int) (items.size() + toDelete.size());
        int done = 0;
        for (auto& f : toDelete) { if (f.exists() && ! f.deleteRecursively()) { failed = true; error = f.getFullPathName(); } progress = (float) ++done / (float) juce::jmax (1, total); }
        for (auto& it : items) { String e; if (! copyItem (it, e)) { failed = true; error = e; } progress = (float) ++done / (float) juce::jmax (1, total); }
        refreshAudioUnits();
        juce::MessageManager::callAsync ([cb = onDone] { if (cb) cb(); });
    }
};

// ------------------------------------------------------------------ UI pieces
class Pill : public juce::Button
{
public:
    explicit Pill (const String& t) : juce::Button (t) {}
    bool primary = false, lit = false;
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.f);
        const bool on = lit || primary;
        g.setColour (on ? kCream : juce::Colours::white.withAlpha (down ? 0.2f : over ? 0.13f : 0.07f));
        if (! isEnabled()) g.setColour (juce::Colours::white.withAlpha (0.04f));
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (juce::Colours::white.withAlpha (0.25f));
        g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.f);
        g.setFont (font (Face::Label, primary ? 15.f : 13.f, 0.06f));
        g.setColour (on ? kInk : (isEnabled() ? kCream : kCream.withAlpha (0.3f)));
        g.drawFittedText (getButtonText(), getLocalBounds().reduced (10, 0), juce::Justification::centred, 1);
    }
};

class Check : public juce::Button
{
public:
    explicit Check (const String& t) : juce::Button (t) { setClickingTogglesState (true); }
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        auto r = getLocalBounds().toFloat();
        auto box = r.removeFromLeft (r.getHeight()).reduced (3.f);
        g.setColour (getToggleState() ? kCream : juce::Colours::white.withAlpha (over ? 0.2f : 0.1f));
        g.fillRoundedRectangle (box, 5.f);
        if (getToggleState())
        {
            juce::Path p; p.startNewSubPath (box.getX() + 5, box.getCentreY()); p.lineTo (box.getCentreX() - 1, box.getBottom() - 6); p.lineTo (box.getRight() - 4, box.getY() + 5);
            g.setColour (kInk); g.strokePath (p, juce::PathStrokeType (2.2f));
        }
        g.setFont (font (Face::Label, 13.5f));
        g.setColour (isEnabled() ? kCream : kCream.withAlpha (0.35f));
        g.drawText (getButtonText(), r.withTrimmedLeft (8.f), juce::Justification::centredLeft);
    }
};

class Card : public juce::Component
{
public:
    Card (int i, const Paths& p) : index (i), paths (p)
    {
        icon = juce::ImageCache::getFromMemory (kPlugins[i].icon, kPlugins[i].iconSize);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    int index;
    bool selected = true;
    std::function<void()> onChange;
    void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && available (paths, index)) { selected = ! selected; repaint(); if (onChange) onChange(); } }
    void paint (juce::Graphics& g) override
    {
        const bool avail = available (paths, index);
        const juce::Colour acc (kPlugins[index].accent);
        auto r = getLocalBounds().toFloat().reduced (4.f);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (r.translated (0, 3), 16.f);
        g.setColour (juce::Colour (0xff14161a));
        g.fillRoundedRectangle (r, 16.f);
        g.setColour (selected && avail ? acc : juce::Colours::white.withAlpha (0.08f));
        g.drawRoundedRectangle (r.reduced (0.5f), 16.f, selected && avail ? 2.f : 1.f);
        auto in = r.reduced (14.f);
        auto ic = in.removeFromTop (64.f).removeFromLeft (64.f);
        g.setOpacity (avail ? 1.f : 0.35f);
        g.drawImage (icon, ic, juce::RectanglePlacement::centred);
        g.setOpacity (1.f);
        // check mark top-right
        auto cb = juce::Rectangle<float> (r.getRight() - 34.f, r.getY() + 12.f, 22.f, 22.f);
        g.setColour (selected && avail ? acc : juce::Colours::white.withAlpha (0.1f));
        g.fillEllipse (cb);
        if (selected && avail)
        {
            juce::Path p; p.startNewSubPath (cb.getX() + 6, cb.getCentreY()); p.lineTo (cb.getCentreX() - 1, cb.getBottom() - 6); p.lineTo (cb.getRight() - 5, cb.getY() + 6);
            g.setColour (kInk); g.strokePath (p, juce::PathStrokeType (2.2f));
        }
        in.removeFromTop (8.f);
        g.setFont (font (Face::Logo, 24.f, 0.04f));
        g.setColour (avail ? kCream : kCream.withAlpha (0.4f));
        g.drawText (String (kPlugins[index].name).toUpperCase(), in.removeFromTop (28.f), juce::Justification::centredLeft);
        g.setFont (font (Face::Label, 13.f));
        g.setColour (kCream.withAlpha (avail ? 0.7f : 0.3f));
        g.drawText (spanish ? String::fromUTF8 (kPlugins[index].tagEs) : String (kPlugins[index].tagEn), in.removeFromTop (18.f), juce::Justification::centredLeft);
        g.setFont (font (Face::Mono, 11.f, 0.05f));
        String st; juce::Colour sc;
        if (! avail) { st = tr ("NOT IN THIS DOWNLOAD", "NO VIENE EN ESTA DESCARGA"); sc = kCream.withAlpha (0.3f); }
        else if (installed (paths, index)) { st = tr ("INSTALLED", "INSTALADO"); sc = acc; }
        else { st = tr ("NOT INSTALLED", "SIN INSTALAR"); sc = kCream.withAlpha (0.5f); }
        g.setColour (sc);
        g.drawText (st, in.removeFromBottom (16.f), juce::Justification::centredLeft);
    }
private:
    const Paths& paths;
    juce::Image icon;
};

// ------------------------------------------------------------------ main component
class MainComponent : public juce::Component, private juce::Timer
{
public:
    explicit MainComponent (Paths p) : paths (std::move (p))
    {
        for (int i = 0; i < kNum; ++i)
        {
            cards.push_back (std::make_unique<Card> (i, paths));
            cards.back()->onChange = [this] { updateButtons(); };
            addAndMakeVisible (*cards.back());
        }
        for (auto* b : { &es, &en }) { addAndMakeVisible (*b); b->setClickingTogglesState (false); }
        es.onClick = [this] { spanish = true; refreshTexts(); };
        en.onClick = [this] { spanish = false; refreshTexts(); };
        for (auto* c : { &vst3, &au, &app }) { addAndMakeVisible (*c); c->setToggleState (true, juce::dontSendNotification); }
       #if ! JUCE_MAC
        au.setVisible (false); au.setToggleState (false, juce::dontSendNotification);
       #endif
        app.setToggleState (false, juce::dontSendNotification);
        for (auto* b : { &all, &none, &install, &uninstall, &folder }) addAndMakeVisible (*b);
        install.primary = true;
        all.onClick = [this] { for (auto& c : cards) c->selected = true; repaint(); updateButtons(); };
        none.onClick = [this] { for (auto& c : cards) c->selected = false; repaint(); updateButtons(); };
        install.onClick = [this] { start (true); };
        uninstall.onClick = [this] { start (false); };
        folder.onClick = [this] { paths.vst3Dir.createDirectory(); paths.vst3Dir.revealToUser(); };
        refreshTexts();
        setSize (940, 700);
        startTimerHz (20);
    }

    void refreshTexts()
    {
        es.lit = spanish; en.lit = ! spanish;
        vst3.setButtonText (tr ("VST3 (Ableton, Cubase, FL, Reaper...)", "VST3 (Ableton, Cubase, FL, Reaper...)"));
        au.setButtonText (tr ("Audio Unit (Logic, GarageBand)", "Audio Unit (Logic, GarageBand)"));
        app.setButtonText (tr ("Standalone apps (use without a DAW)", "Apps sueltas (para usar sin DAW)"));
        all.setButtonText (tr ("Select all", "Elegir todos"));
        none.setButtonText (tr ("Select none", "Ninguno"));
        install.setButtonText (tr ("Install selected", "Instalar seleccionados"));
        uninstall.setButtonText (tr ("Uninstall", "Desinstalar"));
        folder.setButtonText (tr ("Open plugin folder", "Abrir carpeta"));
        if (! busy) status = paths.payload == File() ? tr ("Payload folder not found next to the app.", "No encuentro la carpeta Payload al lado de la app.")
                                                     : tr ("Pick the plugins and press Install.", "Elegí los plugins y tocá Instalar.");
        updateButtons();
        repaint();
    }

    int selectedCount() const { int n = 0; for (auto& c : cards) if (c->selected && available (paths, c->index)) ++n; return n; }
    void updateButtons()
    {
        const int n = selectedCount();
        install.setEnabled (! busy && n > 0 && (vst3.getToggleState() || au.getToggleState() || app.getToggleState()));
        uninstall.setEnabled (! busy && n > 0);
        all.setEnabled (! busy); none.setEnabled (! busy);
    }

    void start (bool doInstall)
    {
        worker = std::make_unique<Worker>();
        for (auto& c : cards)
        {
            if (! c->selected || ! available (paths, c->index)) continue;
            if (doInstall)
                for (auto& it : itemsFor (paths, c->index, vst3.getToggleState(), au.getToggleState(), app.getToggleState())) worker->items.push_back (it);
            else
                for (auto& it : itemsFor (paths, c->index, true, true, true)) worker->toDelete.push_back (it.dst);
        }
        busy = true; installing = doInstall; updateButtons();
        status = doInstall ? tr ("Installing...", "Instalando...") : tr ("Removing...", "Borrando...");
        juce::Component::SafePointer<MainComponent> safe (this);
        worker->onDone = [safe]
        {
            if (safe == nullptr) return;
            safe->finished();
        };
        worker->startThread();
    }

    void finished()
    {
        {
            busy = false;
            if (worker->failed) status = tr ("Could not write: ", "No pude escribir: ") + worker->error + tr ("  (run the installer as administrator)", "  (abrí el instalador como administrador)");
            else status = installing ? tr ("Done! Open your DAW and rescan plugins. Look for \"FUP\" by Fep.", "¡Listo! Abrí tu DAW y buscá plugins de nuevo. Aparecen como \"FUP\" de Fep.")
                                     : tr ("Removed.", "Desinstalado.");
            updateButtons(); repaint();
        }
    }

    ~MainComponent() override { if (worker != nullptr) worker->waitForThreadToExit (20000); }

    void timerCallback() override { if (busy) repaint(); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff050607));
        auto b = getLocalBounds().toFloat().reduced (6.f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff26282e), b.getX(), b.getY(), juce::Colour (0xff0c0d10), b.getRight(), b.getBottom(), false));
        g.fillRoundedRectangle (b, 26.f);
        juce::Random rnd (3);
        for (int y = 0; y < getHeight(); y += 2) { g.setColour ((rnd.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (0.012f + rnd.nextFloat() * 0.02f)); g.fillRect (b.getX() + 10.f, (float) y, b.getWidth() - 20.f, 1.f); }
        g.setColour (juce::Colours::white.withAlpha (0.14f));
        g.drawRoundedRectangle (b.reduced (1.5f), 25.f, 1.2f);

        // header
        auto badge = juce::Rectangle<float> (40.f, 34.f, 74.f, 36.f);
        g.setColour (kCream); g.drawRoundedRectangle (badge, 7.f, 1.8f);
        g.setFont (font (Face::Logo, 22.f, 0.08f));
        g.drawText ("FUP", badge.toNearestInt(), juce::Justification::centred);
        g.setFont (font (Face::Logo, 34.f, 0.02f));
        g.drawText ("fep's usual picks", 128, 30, 420, 44, juce::Justification::centredLeft);
        g.setFont (font (Face::Label, 13.f, 0.14f));
        g.setColour (kCream.withAlpha (0.65f));
        g.drawText (tr ("INSTALLER  -  8 PLUGINS BY FEP", "INSTALADOR  -  8 PLUGINS DE FEP"), 130, 72, 500, 18, juce::Justification::centredLeft);

        // footer status + progress
        auto foot = juce::Rectangle<float> (40.f, (float) getHeight() - 62.f, (float) getWidth() - 80.f, 26.f);
        g.setFont (font (Face::Mono, 12.f));
        g.setColour (kCream.withAlpha (0.85f));
        g.drawFittedText (status, foot.toNearestInt(), juce::Justification::centredLeft, 2);
        if (busy && worker != nullptr)
        {
            auto bar = juce::Rectangle<float> (40.f, (float) getHeight() - 30.f, (float) getWidth() - 80.f, 4.f);
            g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillRoundedRectangle (bar, 2.f);
            g.setColour (kCream); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * worker->progress.load()), 2.f);
        }
        g.setFont (font (Face::Label, 12.5f));
        g.setColour (kCream.withAlpha (0.5f));
        const String where = tr ("Installs to: ", "Se instala en: ") + paths.vst3Dir.getFullPathName();
        g.drawText (where, juce::Rectangle<int> (40, getHeight() - 112, getWidth() - 80, 18), juce::Justification::centredLeft);
    }

    void resized() override
    {
        es.setBounds (getWidth() - 132, 38, 44, 28);
        en.setBounds (getWidth() - 84, 38, 44, 28);
        const int gx = 34, gy = 108, cw = (getWidth() - 2 * gx) / 4, ch = 168;
        for (int i = 0; i < kNum; ++i) cards[(size_t) i]->setBounds (gx + (i % 4) * cw, gy + (i / 4) * ch, cw, ch);
        const int oy = gy + 2 * ch + 14;
        vst3.setBounds (42, oy, 320, 26);
        au.setBounds (42, oy + 30, 320, 26);
        app.setBounds (42, oy + (au.isVisible() ? 60 : 30), 320, 26);
        all.setBounds (getWidth() - 400, oy, 112, 32);
        none.setBounds (getWidth() - 280, oy, 100, 32);
        folder.setBounds (getWidth() - 172, oy, 132, 32);
        install.setBounds (getWidth() - 400, oy + 44, 232, 44);
        uninstall.setBounds (getWidth() - 160, oy + 44, 120, 44);
    }

    void installAllHeadless()
    {
        for (auto& c : cards) c->selected = true;
        vst3.setToggleState (true, juce::dontSendNotification);
        app.setToggleState (true, juce::dontSendNotification);
        start (true);
        worker->waitForThreadToExit (-1);
    }
    bool lastFailed() const { return worker != nullptr && worker->failed.load(); }

private:
    Paths paths;
    std::vector<std::unique_ptr<Card>> cards;
    Pill es { "ES" }, en { "EN" }, all { "" }, none { "" }, install { "" }, uninstall { "" }, folder { "" };
    Check vst3 { "" }, au { "" }, app { "" };
    std::unique_ptr<Worker> worker;
    String status;
    bool busy = false, installing = true;
};

class Window : public juce::DocumentWindow
{
public:
    explicit Window (std::unique_ptr<MainComponent> c)
        : juce::DocumentWindow ("FUP Installer", juce::Colours::black, juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (c.release(), true);
        centreWithSize (getWidth(), getHeight());
        setResizable (false, false);
        setVisible (true);
    }
    void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
};
} // namespace

class FupInstallerApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "FUP Installer"; }
    const juce::String getApplicationVersion() override { return "1.0.0"; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise (const juce::String& cmd) override
    {
        auto args = juce::StringArray::fromTokens (cmd, true);
        for (auto& a : args) a = a.unquoted();
        auto value = [&args] (const char* key) { const int i = args.indexOf (key); return i >= 0 && i + 1 < args.size() ? args[i + 1] : juce::String(); };
        spanish = juce::SystemStats::getUserLanguage().startsWithIgnoreCase ("es");
        if (value ("--lang") == "en") spanish = false;
        if (value ("--lang") == "es") spanish = true;
        const auto root = value ("--root");
        auto comp = std::make_unique<MainComponent> (makePaths (root.isNotEmpty() ? juce::File::getCurrentWorkingDirectory().getChildFile (root) : juce::File()));

        if (args.contains ("--install-all"))
        {
            comp->installAllHeadless();
            setApplicationReturnValue (comp->lastFailed() ? 1 : 0);
            quit();
            return;
        }
        const auto snap = value ("--snapshot");
        if (snap.isNotEmpty())
        {
            auto img = comp->createComponentSnapshot (comp->getLocalBounds(), true, 1.f);
            auto f = juce::File::getCurrentWorkingDirectory().getChildFile (snap);
            f.deleteFile();
            juce::PNGImageFormat png;
            if (auto os = f.createOutputStream()) png.writeImageToStream (img, *os);
            quit();
            return;
        }
        window = std::make_unique<Window> (std::move (comp));
    }
    void shutdown() override { window.reset(); }
    void systemRequestedQuit() override { quit(); }

private:
    std::unique_ptr<Window> window;
};

START_JUCE_APPLICATION (FupInstallerApp)
