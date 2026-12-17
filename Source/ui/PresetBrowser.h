// SE-02 emulation - preset browser (slides out under the panel)
// Developed by byte.
#pragma once
#include <JuceHeader.h>
#include "../PluginProcessor.h"
#include "Controls.h"
#include "BinaryData.h"

class PresetBrowser : public juce::Component, private juce::Timer
{
public:
    static constexpr int H = 300;   // height in panel units (panel is 1590 wide)

    PresetBrowser (SE02Processor& p) : proc (p)
    {
        addAndMakeVisible (patchViewport);
        patchViewport.setViewedComponent (&grid, false);
        patchViewport.setScrollBarsShown (true, false);
        patchViewport.setScrollBarThickness (10);
        folderViewport.setViewedComponent (&folderView, false);
        folderViewport.setScrollBarsShown (true, false);
        folderViewport.setScrollBarThickness (10);
        addAndMakeVisible (folderViewport);
        for (auto* vp : { &patchViewport, &folderViewport })
        {
            vp->getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, theme::orangeLit.withAlpha (0.8f));
            vp->getVerticalScrollBar().setColour (juce::ScrollBar::trackColourId, theme::display);
        }

        search.setTextToShowWhenEmpty ("search patches...", theme::displayText.withAlpha (0.4f));
        search.setColour (juce::TextEditor::backgroundColourId, theme::display);
        search.setColour (juce::TextEditor::textColourId, theme::displayText);
        search.setColour (juce::TextEditor::outlineColourId, theme::sectionLine);
        search.setColour (juce::TextEditor::focusedOutlineColourId, theme::orangeLit);
        search.setFont (theme::mono (15.0f, false));
        search.onTextChange = [this] { rebuildPatches(); };
        search.onEscapeKey = [this] { search.clear(); rebuildPatches(); };
        addAndMakeVisible (search);

        for (auto* b : { &openBtn, &refreshBtn, &fileBtn, &closeBtn })
        {
            b->textInside = true;
            addAndMakeVisible (*b);
        }
        openBtn.text = "OPEN FOLDER";
        refreshBtn.text = "REFRESH";
        fileBtn.text = "LOAD FILE...";
        closeBtn.text = "CLOSE";
        openBtn.onClick = [this] (const juce::ModifierKeys&) {
            auto f = currentFolder();
            (f.isDirectory() ? f : proc.rootFolder()).startAsProcess();
        };
        refreshBtn.onClick = [this] (const juce::ModifierKeys&) { refresh(); };
        fileBtn.onClick = [this] (const juce::ModifierKeys&) {
            chooser = std::make_unique<juce::FileChooser> ("Load SE-02 patch (.PRM)", proc.rootFolder(), "*.PRM;*.prm");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) proc.loadPrmFile (fc.getResult()); });
        };
        closeBtn.onClick = [this] (const juce::ModifierKeys&) { if (onClose) onClose(); };

        folderView.owner = this;
        grid.owner = this;
        setWantsKeyboardFocus (true);
        refresh();
        startTimer (1500);
    }

    std::function<void()> onClose;

    void refresh()
    {
        const auto keep = selectedFolder >= 0 && selectedFolder < folders.size() ? folders[selectedFolder].dir : juce::File();
        const bool keepFactory = selectedFolder >= 0 && selectedFolder < folders.size() && folders[selectedFolder].factory;
        proc.rescanBanks();
        folders.clear();
        folders.add ({ "FACTORY (built-in)", {}, 0, true });
        auto root = proc.rootFolder();
        root.createDirectory();
        addFolders (root, 0);
        selectedFolder = 0;
        for (int i = 0; i < folders.size(); ++i)
            if ((keepFactory && folders[i].factory) || (! keepFactory && folders[i].dir == keep && keep != juce::File()))
                selectedFolder = i;
        if (keep == juce::File() && ! keepFactory) selectInitialFolder();
        lastSignature = signature();
        rebuildPatches();
        resized();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (28, 10);
        r.removeFromTop (30);
        auto bottom = r.removeFromBottom (40);
        auto left = r.removeFromLeft (320);
        folderViewport.setBounds (left);
        folderView.setSize (left.getWidth() - 12, juce::jmax (left.getHeight(), folders.size() * rowH + 8));
        r.removeFromLeft (14);
        patchViewport.setBounds (r);
        layoutGrid();
        bottom.removeFromTop (8);
        search.setBounds (bottom.removeFromLeft (320));
        bottom.removeFromLeft (14);
        closeBtn.setBounds (bottom.removeFromRight (110));
        bottom.removeFromRight (8);
        fileBtn.setBounds (bottom.removeFromRight (140));
        bottom.removeFromRight (8);
        refreshBtn.setBounds (bottom.removeFromRight (110));
        bottom.removeFromRight (8);
        openBtn.setBounds (bottom.removeFromRight (140));
        hintArea = bottom;
    }

    void paint (juce::Graphics& g) override
    {
        auto r = juce::Rectangle<float> (28.0f, 4.0f, (float) getWidth() - 56.0f, (float) getHeight() - 8.0f);
        g.setColour (theme::section.withAlpha (0.55f));
        g.fillRoundedRectangle (r, 9.0f);
        g.setColour (theme::sectionLine);
        g.drawRoundedRectangle (r, 9.0f, 1.3f);
        g.setColour (theme::ink);
        g.setFont (theme::label (14.0f));
        g.drawText ("PRESETS", 40, 10, 200, 24, juce::Justification::left);
        g.setFont (theme::label (11.0f, false));
        g.setColour (theme::inkSoft);
        g.drawText (proc.rootFolder().getFullPathName(), 140, 10, 700, 24, juce::Justification::left);
        g.setColour (theme::ink);
        g.setFont (theme::label (11.0f));
        juce::String cur = folders.isEmpty() ? juce::String() : folders[selectedFolder].name;
        g.drawText (cur.toUpperCase() + "  -  " + juce::String (visible.size()) + " PATCHES",
                    patchViewport.getX(), 10, patchViewport.getWidth(), 24, juce::Justification::right);
        g.setFont (theme::label (10.0f, false));
        g.setColour (theme::inkSoft);
        g.drawText (juce::CharPointer_UTF8 ("Click = load   \xe2\x86\x91\xe2\x86\x93\xe2\x86\x90\xe2\x86\x92 = browse   PgUp/PgDn = folder"),
                    hintArea, juce::Justification::centredLeft);
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        const int n = visible.size();
        if (k == juce::KeyPress::pageUpKey || k == juce::KeyPress::pageDownKey)
        {
            selectFolder (juce::jlimit (0, folders.size() - 1, selectedFolder + (k == juce::KeyPress::pageDownKey ? 1 : -1)));
            return true;
        }
        if (n == 0) return false;
        int idx = currentIndex();
        if (k == juce::KeyPress::downKey) idx += cols;
        else if (k == juce::KeyPress::upKey) idx -= cols;
        else if (k == juce::KeyPress::rightKey) idx += 1;
        else if (k == juce::KeyPress::leftKey) idx -= 1;
        else if (k == juce::KeyPress::returnKey) {}
        else return false;
        loadIndex (juce::jlimit (0, n - 1, idx < 0 && currentIndex() < 0 ? 0 : idx));
        return true;
    }

    void visibilityChanged() override { if (isVisible()) { refresh(); grabKeyboardFocus(); } }

private:
    struct Folder { juce::String name; juce::File dir; int depth = 0; bool factory = false; };
    struct Item { juce::String name; juce::File file; int factoryIndex = -1; int number = 0; };

    static constexpr int rowH = 26;

    void addFolders (const juce::File& dir, int depth)
    {
        if (depth > 3) return;
        auto subs = dir.findChildFiles (juce::File::findDirectories, false);
        subs.sort();
        for (auto& d : subs)
        {
            if (d.getFileName().startsWithChar ('.')) continue;
            folders.add ({ d.getFileName(), d, depth, false });
            addFolders (d, depth + 1);
        }
    }

    void selectInitialFolder()
    {
        // open the folder of the current patch's bank
        const auto bankDir = proc.userFolder (proc.currentBank);
        if (proc.currentBank == SE02Processor::BankA && ! proc.bankList (SE02Processor::BankA).isEmpty()
            && proc.bankList (SE02Processor::BankA)[0].embedded.isNotEmpty()) { selectedFolder = 0; return; }
        for (int i = 0; i < folders.size(); ++i)
            if (folders[i].dir == bankDir) selectedFolder = i;
    }

    juce::File currentFolder() const
    {
        return selectedFolder >= 0 && selectedFolder < folders.size() ? folders[selectedFolder].dir : juce::File();
    }

    juce::String signature() const
    {
        // cheap change detection: folder list + file counts/mod times of the selected folder
        juce::String s;
        auto root = proc.rootFolder();
        for (auto& d : root.findChildFiles (juce::File::findDirectories, true)) s << d.getFullPathName() << ";";
        auto cur = currentFolder();
        if (cur.isDirectory())
            for (auto& f : cur.findChildFiles (juce::File::findFiles, false, "*.PRM;*.prm"))
                s << f.getFileName() << f.getLastModificationTime().toMilliseconds() << ";";
        return s;
    }

    void timerCallback() override
    {
        if (! isShowing()) return;
        if (signature() != lastSignature) refresh();
        else grid.repaint();
    }

    void selectFolder (int i)
    {
        selectedFolder = juce::jlimit (0, folders.size() - 1, i);
        lastSignature = signature();
        rebuildPatches();
        folderView.repaint();
        repaint();
    }

    void rebuildPatches()
    {
        all.clear();
        if (! folders.isEmpty())
        {
            const auto& f = folders[selectedFolder];
            if (f.factory)
            {
                for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
                {
                    int size = 0;
                    if (! juce::String (BinaryData::originalFilenames[i]).endsWithIgnoreCase (".PRM")) continue;
                    if (auto* data = BinaryData::getNamedResource (BinaryData::namedResourceList[i], size))
                    {
                        se02::Patch p;
                        se02::parsePrm (juce::String::fromUTF8 (data, size).toStdString(), p);
                        all.add ({ juce::String (p.name), {}, i, (int) all.size() + 1 });
                    }
                }
            }
            else
            {
                auto files = f.dir.findChildFiles (juce::File::findFiles, false, "*.PRM;*.prm");
                SE02Processor::sortPatchFiles (files);
                for (auto& file : files)
                {
                    se02::Patch p;
                    juce::String nm = file.getFileNameWithoutExtension();
                    if (file.getSize() < 8192 && se02::parsePrm (file.loadFileAsString().toStdString(), p) && ! p.name.empty())
                        nm = juce::String (p.name);
                    const int slot = SE02Processor::hardwareSlot (file);
                    all.add ({ nm, file, -1, slot > 0 ? slot : (int) all.size() + 1 });
                }
            }
        }
        const auto q = search.getText().trim();
        visible.clear();
        for (auto& it : all)
            if (q.isEmpty() || it.name.containsIgnoreCase (q) || it.file.getFileName().containsIgnoreCase (q))
                visible.add (it);
        layoutGrid();
        grid.repaint();
        repaint();
    }

    void layoutGrid()
    {
        const int w = juce::jmax (100, patchViewport.getWidth() - 12);
        cols = juce::jmax (1, w / 280);
        const int rows = (visible.size() + cols - 1) / cols;
        grid.setSize (w, juce::jmax (patchViewport.getHeight(), rows * rowH + 6));
    }

    bool isCurrent (const Item& it) const
    {
        if (it.factoryIndex >= 0)
            return proc.lastLoadedFile == juce::File() && proc.lastFactoryIndex == it.factoryIndex;
        return it.file == proc.lastLoadedFile;
    }

    int currentIndex() const
    {
        for (int i = 0; i < visible.size(); ++i) if (isCurrent (visible.getReference (i))) return i;
        return -1;
    }

    void loadIndex (int i)
    {
        if (i < 0 || i >= visible.size()) return;
        const auto& it = visible.getReference (i);
        if (it.factoryIndex >= 0)
        {
            int size = 0;
            if (auto* data = BinaryData::getNamedResource (BinaryData::namedResourceList[it.factoryIndex], size))
            {
                proc.loadPrmText (juce::String::fromUTF8 (data, size), it.name);
                proc.lastLoadedFile = juce::File();
                proc.lastFactoryIndex = it.factoryIndex;
            }
        }
        else proc.loadFromBrowser (it.file);
        // keep the selection visible
        const int row = i / cols;
        const int y = row * rowH;
        auto view = patchViewport.getViewArea();
        if (y < view.getY()) patchViewport.setViewPosition (0, y);
        else if (y + rowH > view.getBottom()) patchViewport.setViewPosition (0, y + rowH - view.getHeight());
        grid.repaint();
        repaint();
    }

    // ---------------------------------------------------------------- folder list
    struct FolderView : public juce::Component
    {
        PresetBrowser* owner = nullptr;
        void paint (juce::Graphics& g) override
        {
            g.setColour (theme::display);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 5.0f);
            for (int i = 0; i < owner->folders.size(); ++i)
            {
                const auto& f = owner->folders.getReference (i);
                auto row = juce::Rectangle<int> (4, 4 + i * rowH, getWidth() - 8, rowH - 2);
                const bool sel = i == owner->selectedFolder;
                if (sel)
                {
                    g.setColour (theme::orangeLit.withAlpha (0.9f));
                    g.fillRoundedRectangle (row.toFloat(), 3.0f);
                }
                g.setColour (sel ? theme::display : (f.factory ? theme::displayText : theme::panel.withAlpha (0.85f)));
                g.setFont (theme::mono (14.0f, sel || f.factory));
                const int indent = 10 + f.depth * 16;
                juce::String icon = f.factory ? juce::String (juce::CharPointer_UTF8 ("\xe2\x97\x86 ")) : juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xb8 "));
                g.drawText (icon + f.name, row.withTrimmedLeft (indent), juce::Justification::centredLeft, true);
            }
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            const int i = (e.y - 4) / rowH;
            if (i >= 0 && i < owner->folders.size()) owner->selectFolder (i);
            owner->grabKeyboardFocus();
        }
    };

    // ---------------------------------------------------------------- patch grid
    struct Grid : public juce::Component
    {
        PresetBrowser* owner = nullptr;
        int hover = -1;
        void paint (juce::Graphics& g) override
        {
            g.setColour (theme::display);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 5.0f);
            const int cols = owner->cols;
            const int cw = (getWidth() - 8) / cols;
            if (owner->visible.isEmpty())
            {
                g.setColour (theme::panel.withAlpha (0.5f));
                g.setFont (theme::mono (14.0f, false));
                g.drawText (owner->all.isEmpty() ? "No .PRM files in this folder" : "No match", getLocalBounds(), juce::Justification::centred);
                return;
            }
            for (int i = 0; i < owner->visible.size(); ++i)
            {
                const auto& it = owner->visible.getReference (i);
                auto cell = juce::Rectangle<int> (4 + (i % cols) * cw, 3 + (i / cols) * rowH, cw - 4, rowH - 2);
                const bool cur = owner->isCurrent (it);
                if (cur) { g.setColour (theme::orangeLit); g.fillRoundedRectangle (cell.toFloat(), 3.0f); }
                else if (i == hover) { g.setColour (theme::panel.withAlpha (0.12f)); g.fillRoundedRectangle (cell.toFloat(), 3.0f); }
                g.setFont (theme::mono (12.0f, false));
                g.setColour (cur ? theme::display.withAlpha (0.7f) : theme::displayText.withAlpha (0.55f));
                g.drawText (juce::String (it.number).paddedLeft ('0', 3), cell.removeFromLeft (40).withTrimmedLeft (6), juce::Justification::centredLeft);
                g.setFont (theme::mono (14.0f, true));
                g.setColour (cur ? theme::display : theme::displayText);
                g.drawText (it.name, cell.reduced (2, 0), juce::Justification::centredLeft, true);
            }
        }
        int indexAt (juce::Point<int> p) const
        {
            const int cols = owner->cols;
            const int cw = (getWidth() - 8) / cols;
            const int c = (p.x - 4) / juce::jmax (1, cw), r = (p.y - 3) / rowH;
            if (c < 0 || c >= cols || r < 0) return -1;
            const int i = r * cols + c;
            return i < owner->visible.size() ? i : -1;
        }
        void mouseMove (const juce::MouseEvent& e) override { const int h = indexAt (e.getPosition()); if (h != hover) { hover = h; repaint(); } }
        void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
        void mouseDown (const juce::MouseEvent& e) override
        {
            owner->grabKeyboardFocus();
            const int i = indexAt (e.getPosition());
            if (i >= 0) owner->loadIndex (i);
        }
    };

    SE02Processor& proc;
    juce::Array<Folder> folders;
    juce::Array<Item> all, visible;
    int selectedFolder = 0, cols = 4;
    FolderView folderView;
    juce::Viewport folderViewport;
    Grid grid;
    juce::Viewport patchViewport;
    juce::TextEditor search;
    LedButton openBtn, refreshBtn, fileBtn, closeBtn;
    juce::Rectangle<int> hintArea;
    juce::String lastSignature;
    std::unique_ptr<juce::FileChooser> chooser;
};
