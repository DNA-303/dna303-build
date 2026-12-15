// Headless regression test for the MODS drawer layout.
//
// It builds the real editor, opens the drawer without resizing the window, and checks that
// the drawer is inside the editor/view bounds and that a dial drag reaches the parameter.
// Build with: cmake --build build --target tb303drawertest
// Run:     ./build/tb303drawertest_artefacts/Release/tb303drawertest

#include "PluginEditor.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <cstdio>

namespace
{
int failures = 0;

void check (bool condition, const char* what)
{
    std::printf ("%s: %s\n", condition ? "ok  " : "FAIL", what);
    if (!condition)
        ++failures;
}

juce::Component* modsPanel (juce::Component& view)
{
    // The drawer is the view's only child component.
    return view.getChildComponent (0);
}

juce::MouseEvent makeEvent (juce::Component& component, juce::Point<float> local)
{
    const auto source = juce::Desktop::getInstance().getMainMouseSource();
    return juce::MouseEvent (source, local, juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                            &component, &component, juce::Time::getCurrentTime(), local, juce::Time::getCurrentTime(), 1, false);
}

float parameterValue (TB303Processor& proc, const char* id)
{
    if (auto* p = proc.params().getParameter (id))
        return p->getValue();
    return -1.0f;
}

// Drag a dial in the drawer. The point is given in editor coordinates; the hit test and the
// view's scale transform must map it onto the drawer before the drawer sees it.
bool dragDial (TB303Editor& editor, juce::Component& drawer, juce::Point<float> editorPos, float dy,
               TB303Processor& proc, const char* paramId, float& valueAfter)
{
    if (editor.getComponentAt (editorPos) != &drawer)
        return false;

    const auto local = drawer.getLocalPoint (&editor, editorPos);
    const auto down = makeEvent (drawer, local);
    drawer.mouseDown (down);
    drawer.mouseDrag (down.withNewPosition (local + juce::Point<float> (0.0f, dy)));
    drawer.mouseUp (down);
    valueAfter = parameterValue (proc, paramId);
    return true;
}

bool clickPoint (TB303Editor& editor, juce::Component& drawer, juce::Point<float> editorPos)
{
    if (editor.getComponentAt (editorPos) != &drawer)
        return false;

    const auto local = drawer.getLocalPoint (&editor, editorPos);
    const auto event = makeEvent (drawer, local);
    drawer.mouseDown (event);
    drawer.mouseUp (event);
    return true;
}
} // namespace

int main()
{
    TB303Processor proc (nullptr);
    TB303Editor editor (proc);
    editor.setVisible (true); // headless: no peer, but hit testing still needs the visible flag

    auto* view = dynamic_cast<HardwareView*> (editor.getChildComponent (0));
    auto* drawer = modsPanel (*view);
    check (view != nullptr, "editor has a HardwareView child");
    check (drawer != nullptr, "view has a MODS drawer child");
    if (view == nullptr || drawer == nullptr)
        return 1;

    // 1. Fresh launch at default dimensions, MODS closed.
    editor.setSize (1200, 608);
    check (editor.getWidth() == 1200 && editor.getHeight() == 608, "default window is 1200x608");
    check (view->getBounds() == juce::Rectangle<int> (0, 0, 1200, 608), "view is 1200x608 when closed");
    check (! view->modsOpen(), "MODS starts closed");
    check (! drawer->isVisible(), "drawer starts hidden");

    // 2. Open MODS immediately, with no resize in between.
    view->setModsOpen (true);
    check (view->modsOpen(), "MODS opens");
    check (editor.getHeight() == 1038, "window grows to 1038 when MODS opens");
    check (view->getBounds() == juce::Rectangle<int> (0, 0, 1200, 1038), "view includes the drawer height");
    check (drawer->getBounds() == juce::Rectangle<int> (0, 608, 1200, 430), "drawer sits below the bar");
    check (drawer->getBounds().getBottom() <= editor.getHeight(), "drawer bottom is inside the window");
    check (drawer->getBounds().getBottom() <= view->getHeight(), "drawer bottom is inside the view");
    check (drawer->isVisible(), "drawer is visible");

    // 3. The bottom row of dials (dial 15, local y 356) must be hittable and draggable.
    const auto bottomDial = juce::Point<float> (1104.0f, 608.0f + 356.0f);
    const auto topDial = juce::Point<float> (108.0f, 608.0f + 286.0f);
    const float before = parameterValue (proc, "auxvca");
    float after = before;
    if (! dragDial (editor, *drawer, bottomDial, -40.0f, proc, "auxvca", after))
        check (false, "bottom dial hit test lands on the drawer");
    else
        check (std::abs (after - before) > 0.01f, "bottom dial drag changes its parameter");

    // A top dial, to separate a hit-test problem from a bottom-edge problem.
    const float topBefore = parameterValue (proc, "lforate");
    float topAfter = topBefore;
    if (! dragDial (editor, *drawer, topDial, -40.0f, proc, "lforate", topAfter))
        check (false, "top dial hit test lands on the drawer");
    else
        check (std::abs (topAfter - topBefore) > 0.01f, "top dial drag changes its parameter");

    // Render the open drawer at the default size for a visual check.
    {
        const auto image = editor.createComponentSnapshot (editor.getLocalBounds(), true, 2.0f);
        const auto file = juce::File ("/tmp/tb303_drawer.png");
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (image, out);
        out.flush();
        check (file.existsAsFile(), "wrote /tmp/tb303_drawer.png");

        // The bottom row of dials (dial 15) must actually be rendered inside the window,
        // not merely laid out: count bright pixels in its 2x rectangle.
        int bright = 0;
        for (int y = 1840; y < 2010; ++y)
            for (int x = 2090; x < 2330; ++x)
                if (image.getPixelAt (x, y).getPerceivedBrightness() > 0.5f)
                    ++bright;
        check (bright > 50, "bottom row of dials is rendered inside the window");
    }

    // 4. The real CLOSE button, then reopen.
    const auto closeButton = juce::Point<float> (1200.0f - 120.0f + 46.0f, 608.0f + 14.0f + 15.0f);
    if (! clickPoint (editor, *drawer, closeButton))
        check (false, "CLOSE hit test lands on the drawer");
    else
        check (! view->modsOpen(), "CLOSE closes the drawer");
    check (editor.getHeight() == 608, "window shrinks after CLOSE");
    check (! drawer->isVisible(), "drawer hides after CLOSE");

    view->setModsOpen (true);
    check (editor.getHeight() == 1038, "window grows again on reopen");
    check (drawer->isVisible(), "drawer is visible on reopen");
    if (! dragDial (editor, *drawer, bottomDial, -40.0f, proc, "auxvca", after))
        check (false, "reopened bottom dial hit test lands on the drawer");
    else
        check (std::abs (after - before) > 0.01f, "reopened bottom dial drag changes its parameter");

    // 5. Smaller window while MODS is open (the reported case).
    editor.setSize (900, 779); // 900 * 1038 / 1200
    check (view->getBounds() == juce::Rectangle<int> (0, 0, 1200, 1038), "view keeps its 1200-wide layout when resized");
    const auto smallScale = 900.0f / 1200.0f;
    const auto smallDial = juce::Point<float> (1104.0f * smallScale, (608.0f + 356.0f) * smallScale);
    if (! dragDial (editor, *drawer, smallDial, -30.0f, proc, "auxvca", after))
        check (false, "small-window bottom dial hit test lands on the drawer");
    else
        check (std::abs (after - before) > 0.01f, "small-window bottom dial drag changes its parameter");

    // 6. Larger window while MODS is open.
    editor.setSize (1600, 1384); // 1600 * 1038 / 1200
    const auto largeScale = 1600.0f / 1200.0f;
    const auto largeDial = juce::Point<float> (1104.0f * largeScale, (608.0f + 356.0f) * largeScale);
    if (! dragDial (editor, *drawer, largeDial, -30.0f, proc, "auxvca", after))
        check (false, "large-window bottom dial hit test lands on the drawer");
    else
        check (std::abs (after - before) > 0.01f, "large-window bottom dial drag changes its parameter");

    // 7. A pre-scaled window (saved scale 0.75), MODS opened immediately.
    TB303Processor scaledProc (nullptr);
    scaledProc.params().state.setProperty ("scale", 0.75, nullptr);
    TB303Editor scaledEditor (scaledProc);
    scaledEditor.setVisible (true); // headless: no peer, but hit testing needs the visible flag
    auto* scaledView = dynamic_cast<HardwareView*> (scaledEditor.getChildComponent (0));
    auto* scaledDrawer = modsPanel (*scaledView);
    check (scaledEditor.getWidth() == 900 && scaledEditor.getHeight() == 456, "scaled window is 900x456 when closed");
    scaledView->setModsOpen (true);
    check (scaledEditor.getHeight() == 779, "scaled window grows to 779 when MODS opens");
    check (scaledDrawer->getScreenBounds().getBottom() <= scaledEditor.getHeight(),
           "scaled drawer bottom is inside the window");
    const auto scaledDial = juce::Point<float> (1104.0f * 0.75f, (608.0f + 356.0f) * 0.75f);
    const float scaledBefore = parameterValue (scaledProc, "auxvca");
    float scaledAfter = scaledBefore;
    if (! dragDial (scaledEditor, *scaledDrawer, scaledDial, -30.0f, scaledProc, "auxvca", scaledAfter))
        check (false, "scaled-window bottom dial hit test lands on the drawer");
    else
        check (std::abs (scaledAfter - scaledBefore) > 0.01f, "scaled-window bottom dial drag changes its parameter");

    std::printf ("\n%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}