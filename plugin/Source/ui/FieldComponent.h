// SpinDrum — the field: background, guides (pitch lines, pan centre), the spins (N squares on a ring + the
// numeral, turning), the 12 o'clock marks, the hit flashes, selection and the mouse (docs/DESIGN.md §5).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <JuceHeader.h>
#include "../Model.h"

namespace spindrum
{

class FieldComponent : public juce::Component,
                       public juce::TooltipClient,
                       private Model::Listener,
                       private juce::Timer
{
public:
    explicit FieldComponent (Model&);
    ~FieldComponent() override;

    /** The number key held now (1..10, 0 = none): number + click on the field creates a spin. */
    std::function<int()> heldNumber;
    /** Called when a spin was created with a held number key (so its release does not change shapes). */
    std::function<void()> onCreatedWithKey;
    std::function<void()> onImportSound;   // the context menu's "import sound…" (Load Sample(s))

    /** Esc during a drag: the spins go back, the box leaves the selection as it was, a sound is not copied. False when no drag is on. */
    bool cancelDrag();
    bool isDraggingSound() const { return drag == Drag::Sound && moved; }
    juce::String soundLabel() const { return soundAll ? "copy all" : "copy sound"; }   // next to the pointer
    bool isDragging() const { return drag != Drag::None; }
    void cloneSelected();                  // the context menu's "clone spin(s)"
    /** Audio files dragged from outside over spin `id` (-1 = none): the spins that will get the sound are ringed. */
    void setFileDropSpin (int id) { if (id != fileDropId) { fileDropId = id; repaint(); } }
    int fileDropSpin() const { return fileDropId; }

    void invalidateGuides() { guides = {}; repaint(); }

    // geometry (also used by the tests)
    float scale() const;
    float sizeOf (const Spin& s) const;                    // px: 52..112 (as the original) x scale
    juce::Point<float> centreOf (const Spin& s) const;
    int pitchStepCents() const;   // Cents grid: 10 when the marks are 2 px apart or more, else 50 (as Lauki)
    // where the spins grabbed at mouse down go for a mouse move of `delta` pixels (each one snapped to the grid)
    std::vector<std::pair<int, juce::Point<float>>> draggedPositions (juce::Point<float> delta) const;
    juce::Point<float> toNorm (juce::Point<float> px) const;
    int spinAt (juce::Point<float> px) const;              // id, -1 = none (the top one)

    void paint (juce::Graphics&) override;
    void resized() override { invalidateGuides(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hoverId = -1; }
    juce::String getTooltip() override;

private:
    void timerCallback() override;
    void spinsChanged() override { repaint(); }
    void selectionChanged() override { repaint(); }
    void settingsChanged() override { invalidateGuides(); }
    void libraryChanged() override { repaint(); }

    void paintGuides (juce::Graphics&);
    void paintSpin (juce::Graphics&, const Spin&, double now);
    void endDrag();
    void showSpinMenu (int id);
    void paintSoundDrag (juce::Graphics&);
    void updateSoundAll (bool shift);
    void paintTargets (juce::Graphics&, const std::vector<int>& ids);

    Model& model;
    juce::Image guides;
    ixi::BackImage::Scaled scaledImage;   // the user's image at the field's size
    juce::String guidesKey;

    // Sound: the right button pressed on a spin; a click opens its menu, a drag copies its sound (guide §3)
    enum class Drag { None, Spins, Box, Sound } drag = Drag::None;
    static constexpr float SOUND_DRAG_PX = 4.0f;           // less than this is a click (the menu)
    bool soundAll = false;                                 // Shift (or no sound to give): copies every setting too
    juce::Point<float> soundPointer;                       // px, where the dragged sound is
    int soundTarget = -1;                                  // the spin under it (never the source)
    int buttonsUpTicks = 0;
    int fileDropId = -1;                                   // spin under audio files dragged from outside                                // timer ticks with no button down during a drag
    int grabbedId = -1, hoverId = -1;
    juce::Point<float> dragStart;                          // px
    std::vector<std::pair<int, juce::Point<float>>> dragFrom;   // id -> normalised position at mouse down
    juce::Rectangle<float> box;
    bool boxAdds = false, moved = false, clickedInGroup = false;
    std::set<int> boxBase;
    std::set<int> boxFrom;                                 // the selection before the box, for Esc

    std::array<uint32_t, MAX_SPINS> lastHits {};
    std::array<double, MAX_SPINS> flashUntil {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FieldComponent)
};

} // namespace spindrum
