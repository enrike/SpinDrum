/*
    ixi audio — real full screen for the standalone window (guide §3 "Full screen"). SPDX-License-Identifier: GPL-3.0-or-later

    JUCE's kiosk mode plus what it leaves out:
      - Linux: JUCE only gives the window the size of the screen; the window manager does not know, so a panel (KDE, GNOME)
        can stay on top. The window also asks for _NET_WM_STATE_FULLSCREEN (LinuxFullScreen.cpp).
      - the standalone's "Options" button is hidden with the title bar.
      - closing the app in full screen: call leaveBeforeQuit() in the app's shutdown(), before the window is deleted, so
        the window's position that JUCE saves is the normal one.
    In a plugin there is nothing to do here: the window belongs to the host and the field fills the editor.
*/
#pragma once

#include <JuceHeader.h>

namespace ixi
{
/** Linux: asks the window manager for the full screen state (LinuxFullScreen.cpp); elsewhere it does nothing. */
void setWindowManagerFullScreen (void* nativeWindowHandle, bool on);

struct FullScreen
{
    static void set (juce::Component& editor, bool on)
    {
        if (auto* window = editor.findParentComponentOfClass<juce::DocumentWindow>())
            setWindow (*window, on);
    }

    static void leaveBeforeQuit()
    {
        if (auto* window = dynamic_cast<juce::DocumentWindow*> (juce::Desktop::getInstance().getKioskModeComponent()))
            setWindow (*window, false);
    }

private:
    static void setWindow (juce::DocumentWindow& window, bool on)
    {
        auto& desktop = juce::Desktop::getInstance();
        if (window.getPeer() == nullptr || on == (desktop.getKioskModeComponent() == &window)) return;
        // before JUCE changes the bounds: the window manager keeps the normal ones, to restore them
        setWindowManagerFullScreen (window.getPeer()->getNativeHandle(), on);
        desktop.setKioskModeComponent (on ? &window : nullptr, false);
        for (auto* c : window.getChildren())
            if (auto* options = dynamic_cast<juce::TextButton*> (c)) options->setVisible (! on);
        window.resized();   // with / without the title bar, also when the size is the same
    }
};
} // namespace ixi
