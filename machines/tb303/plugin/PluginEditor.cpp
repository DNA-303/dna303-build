#include "PluginEditor.h"

#include <cmath>
#include <cstdio>

TB303Editor::TB303Editor(TB303Processor &p) : AudioProcessorEditor(&p), m_proc(p), m_view(p)
{
	// Read first: setting the limits resizes the window, which saves its scale.
	const double scale = double(m_proc.params().state.getProperty("scale", 0.704));
	constexpr int w = HardwareView::kWidth;
	const int h = m_view.desiredHeight();
	addAndMakeVisible(m_view);
	m_view.onModsToggled = [this] { updateWindowForDrawer(); };
	setResizable(true, true);
	setResizeLimits(w / 2, HardwareView::kHeight / 2, w * 2, (HardwareView::kHeight + HardwareView::kDrawerHeight) * 2);
	getConstrainer()->setFixedAspectRatio(double(w) / h);
	setSize(juce::roundToInt(w * scale), juce::roundToInt(h * scale));
	if (juce::JUCEApplicationBase::isStandaloneApp())
		m_view.grabKeyboardFocus(); // in a DAW the computer keys stay the DAW's
	if (p.wrapperType == juce::AudioProcessor::wrapperType_Standalone)
		runSnapshotIfAsked();
}

TB303Editor::~TB303Editor() = default;

void TB303Editor::updateWindowForDrawer()
{
	const int w = HardwareView::kWidth;
	const int h = m_view.desiredHeight();
	setResizeLimits(w / 2, HardwareView::kHeight / 2, w * 2, (HardwareView::kHeight + HardwareView::kDrawerHeight) * 2);
	getConstrainer()->setFixedAspectRatio(double(w) / h);
	int width = juce::jmax(getWidth(), w / 2);
	if (h > HardwareView::kHeight) {
		// Drawer open: if the taller window would run off the bottom of the screen, make the whole
		// plugin smaller (same shape) so the drawer ends at the bottom edge of the display.
		const auto *display = juce::Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds());
		if (display != nullptr) {
			const int wanted = static_cast<int> (std::ceil (width * double (h) / double (w)));
			const int limit = display->userArea.getBottom() - 12;
			int over = getScreenY() + wanted - limit;
			if (over > 0) {
				// First choice: slide the window up the screen so the drawer fits at the same size.
				if (auto *top = getTopLevelComponent()) {
					const int room = juce::jmax(0, top->getScreenY() - display->userArea.getY());
					const int shift = juce::jmin(over, room);
					if (shift > 0) {
						top->setTopLeftPosition(top->getX(), top->getY() - shift);
						m_movedUpBy += shift;
					}
				}
				over = getScreenY() + wanted - limit;
			}
			if (over > 0) {
				// Still too tall (small screen): also make the plugin smaller, same shape.
				m_widthBeforeDrawer = width;
				const int available = limit - getScreenY();
				width = juce::jmax(w / 2, static_cast<int> (std::floor (available * double (w) / double (h))));
			} else {
				m_widthBeforeDrawer = 0;
			}
		}
	} else if (m_widthBeforeDrawer > 0) {
		width = m_widthBeforeDrawer; // drawer closed: back to the size it was
		m_widthBeforeDrawer = 0;
	}
	if (h <= HardwareView::kHeight && m_movedUpBy > 0) {
		if (auto *top = getTopLevelComponent()) // and back to where it was on the screen
			top->setTopLeftPosition(top->getX(), top->getY() + m_movedUpBy);
		m_movedUpBy = 0;
	}
	// Ceil, not round: the view is 1200 units wide scaled to the window, so a fractional
	// scale can make the drawer's last pixel a fraction tall. Rounding down would clip it.
	setSize(width, static_cast<int> (std::ceil (width * double (h) / double (w))));
}

// Standalone self-test: --snapshot out.png [--scale x] [--run] [--keys] [--service [--step TM-1]] [--service-test]
// Shows the view (with --service, the boards), waits for the LEDs to settle, writes a 2x PNG
// and quits.
void TB303Editor::runSnapshotIfAsked()
{
	const auto args = juce::JUCEApplicationBase::getCommandLineParameterArray();
	const int at = args.indexOf("--snapshot");
	if (at < 0 || at + 1 >= args.size())
		return;
	const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile(args[at + 1]);
	const int s = args.indexOf("--scale");
	const double scale = s >= 0 && s + 1 < args.size() ? args[s + 1].getDoubleValue() : 1.0;
	const bool mods = args.contains("--mods");
	setSize(juce::roundToInt(HardwareView::kWidth * scale),
			juce::roundToInt((HardwareView::kHeight + (mods ? HardwareView::kDrawerHeight : 0.0)) * scale));
	if (mods)
		m_view.setModsOpen(true);
	if (args.contains("--keys"))
		m_view.showKeys(true);
	if (args.contains("--run"))
		m_proc.toggleRun();
	if (args.contains("--service-test")) {
		m_view.setService(false);
		for (const auto &line : m_view.serviceSelfTest())
			std::printf("%s\n", line.toRawUTF8());
		std::fflush(stdout);
	}
	if (args.contains("--service"))
		m_view.setService(true);
	const int step = args.indexOf("--step");
	if (step >= 0 && step + 1 < args.size())
		m_view.setServiceTrim(args[step + 1].getIntValue());
	const bool ringTest = args.contains("--service-test");
	if (ringTest) {
		// TM3's step as the notes set it up: the scope should time the unit's 2 ms ring on TP6.
		m_view.setService(true);
		m_view.setServiceTrim(2);
		for (const auto &[id, v] : {std::pair<const char *, float>{"cutoff", 0.5f}, {"resonance", 1.0f}, {"envmod", 0.0f}, {"decay", 0.0f}, {"accent", 0.0f}})
			m_proc.params().getParameter(id)->setValueNotifyingHost(v);
	}
	juce::Timer::callAfterDelay(2500, [safe = juce::Component::SafePointer<TB303Editor>(this), out, ringTest] {
		if (safe == nullptr)
			return;
		if (ringTest) {
			const auto r = safe->m_view.scopeReading();
			const double ms = r.fromFirstOccurrenceOf("ring ", false, false).getDoubleValue();
			std::printf("%s  the scope times TP6's ring at %s (the trims say %.2f ms)\n", std::abs(ms - 2.5) < 0.15 ? "ok   " : "FAIL ",
			            r.toRawUTF8(), tb303::trims::ringMs(safe->m_proc.trims()));
			std::fflush(stdout);
		}
		const auto image = safe->createComponentSnapshot(safe->getLocalBounds(), true, 2.0f);
		out.deleteFile();
		juce::FileOutputStream stream(out);
		juce::PNGImageFormat().writeImageToStream(image, stream);
		stream.flush();
		juce::JUCEApplicationBase::quit();
	});
}

void TB303Editor::resized()
{
	if (getWidth() <= 0)
		return;
	const float scale = float(getWidth()) / float(HardwareView::kWidth);
	m_view.resizing();
	// Size the view to the whole front panel plus the drawer when MODS is open. Pinning it to
	// kHeight left the drawer below the view's bottom edge, so it was clipped and never hit.
	m_view.setBounds(0, 0, HardwareView::kWidth, m_view.desiredHeight());
	m_view.setTransform(juce::AffineTransform::scale(scale));
	m_proc.params().state.setProperty("scale", scale, nullptr);
}
