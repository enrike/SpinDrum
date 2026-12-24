// ixi audio — FullScreen.h's request to the window manager (EWMH). Apart because Xlib's macros clash with JUCE's names.
// SPDX-License-Identifier: GPL-3.0-or-later
#if defined (__linux__) || defined (__FreeBSD__)
 #include <X11/Xlib.h>
 #include <dlfcn.h>
#endif

namespace ixi
{
void setWindowManagerFullScreen (void* nativeWindowHandle, bool on);

void setWindowManagerFullScreen (void* nativeWindowHandle, bool on)
{
   #if defined (__linux__) || defined (__FreeBSD__)
    // JUCE has loaded libX11 at run time; a connection of our own, as the held keys
    void* lib = dlopen ("libX11.so.6", RTLD_LAZY | RTLD_NOLOAD);
    if (lib == nullptr || nativeWindowHandle == nullptr) return;
    const auto open = (decltype (&XOpenDisplay)) dlsym (lib, "XOpenDisplay");
    const auto atom = (decltype (&XInternAtom)) dlsym (lib, "XInternAtom");
    const auto rootOf = (decltype (&XDefaultRootWindow)) dlsym (lib, "XDefaultRootWindow");
    const auto send = (decltype (&XSendEvent)) dlsym (lib, "XSendEvent");
    const auto sync = (decltype (&XSync)) dlsym (lib, "XSync");
    const auto close = (decltype (&XCloseDisplay)) dlsym (lib, "XCloseDisplay");
    if (open != nullptr && atom != nullptr && rootOf != nullptr && send != nullptr && sync != nullptr && close != nullptr)
    {
        if (Display* display = open (nullptr))
        {
            XEvent ev {};
            ev.xclient.type = ClientMessage;
            ev.xclient.window = (Window) nativeWindowHandle;
            ev.xclient.message_type = atom (display, "_NET_WM_STATE", False);
            ev.xclient.format = 32;
            ev.xclient.data.l[0] = on ? 1 : 0;   // add / remove
            ev.xclient.data.l[1] = (long) atom (display, "_NET_WM_STATE_FULLSCREEN", False);
            ev.xclient.data.l[3] = 1;            // from an application
            send (display, rootOf (display), False, SubstructureRedirectMask | SubstructureNotifyMask, &ev);
            sync (display, False);
            close (display);
        }
    }
    dlclose (lib);
   #else
    (void) nativeWindowHandle; (void) on;
   #endif
}
} // namespace ixi
