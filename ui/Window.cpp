#include "Window.h"

namespace ui {

/** What a person set up stays while the host runs, also when it closes the window and opens it again. */
static juce::Point<int>& lastSize() { static juce::Point<int> size { Window::width, Window::height }; return size; }
static Window::View& lastView() { static auto view = Window::View::Play; return view; }

Window::Window (juce::AudioProcessor& p, BoardModel& boards, const Parts& parts)
    : AudioProcessorEditor (p), mix_ (p, parts)
{
    setLookAndFeel (&look_);
    setOpaque (true);
    setTitle (p.getName());
    addAndMakeVisible (stage_);
    stage_.setInterceptsMouseClicks (false, true);

    pedals_ = std::make_unique<PedalsView> (boards);
    if (parts.play != nullptr) play_ = std::make_unique<PlayView> (p, *parts.play, parts.presets);
    if (parts.riffs != nullptr) riffs_ = std::make_unique<RiffsView> (*parts.riffs);
    everyView ([this] (View, juce::Component& c) { stage_.addChildComponent (c); });

    bar_.name = p.getName().toUpperCase();
    stage_.addAndMakeVisible (bar_);
    const auto addTab = [this] (View v, const juce::String& name)
    {
        auto tab = std::make_unique<TextButton> (name, TextButton::Kind::Tab);
        tab->onClick = [this, v] { show (v); };
        bar_.addAndMakeVisible (*tab);
        tabs_.emplace_back (v, std::move (tab));
    };
    everyView ([&] (View v, juce::Component& c) { addTab (v, c.getTitle()); });
    if (riffs_ != nullptr)
    {
        stop_.setTitle ("Stop the riff");
        stop_.setToggleState (true, juce::dontSendNotification);
        stop_.onClick = [this] { riffs_->play (false); };
        bar_.addChildComponent (stop_);
        riffs_->onPlaying = [this] { refresh(); };
    }

    for (auto* each : p.getParameters())
        if (auto* own = dynamic_cast<juce::RangedAudioParameter*> (each); own != nullptr && own->paramID == "output_gain")
        {
            output_ = std::make_unique<LevelBar> (*own);
            bar_.addAndMakeVisible (*output_);
        }

    if (parts.presets != nullptr)
    {
        presetBar_ = std::make_unique<PresetBar> (*parts.presets);
        presetBar_->onOpen = [this] { showPresets (! listing_); };
        bar_.addAndMakeVisible (*presetBar_);
        presets_ = std::make_unique<PresetsView> (*parts.presets);
        presets_->onClose = [this] { showPresets (false); };
        stage_.addChildComponent (*presets_);
    }

    if (parts.controllers != nullptr) offerControllers (*this, *parts.controllers);
    show (play_ == nullptr && lastView() == View::Play ? View::Pedals : lastView());
    const auto size = lastSize(); // before the limits below set their own
    setResizable (true, true);
    setResizeLimits (900, 560, width * 5 / 2, height * 5 / 2);
    setSize (size.x, size.y);
}

Window::~Window()
{
    if (riffs_ != nullptr) riffs_->onPlaying = nullptr; // it stops as it goes, when others are gone already
    setLookAndFeel (nullptr);
}

void Window::show (View v)
{
    lastView() = view_ = v;
    listing_ = false;
    refresh();
}

void Window::showPresets (bool list)
{
    listing_ = list && presets_ != nullptr;
    refresh();
    if (listing_ && isShowing()) presets_->list().grabKeyboardFocus();
}

/** Only what is open is visible, so that nothing else draws. */
void Window::refresh()
{
    for (auto& [each, tab] : tabs_) tab->setToggleState (each == view_ && ! listing_, juce::dontSendNotification);
    everyView ([this] (View each, juce::Component& c) { c.setVisible (each == view_ && ! listing_); });
    stop_.setVisible (riffs_ != nullptr && riffs_->isPlaying() && ! riffs_->isVisible());
    if (presets_ == nullptr) return;
    presets_->setVisible (listing_);
    presetBar_->setOpen (listing_);
}

void Window::resized()
{
    if (pedals_ == nullptr || getWidth() < 1 || getHeight() < 1) return;
    lastSize() = { getWidth(), getHeight() };
    zoom_ = juce::jmin (static_cast<float> (getWidth()) / static_cast<float> (width), static_cast<float> (getHeight()) / static_cast<float> (height));
    stage_.setTransform (juce::AffineTransform::scale (zoom_));
    stage_.setBounds (0, 0, juce::roundToInt (std::ceil (static_cast<float> (getWidth()) / zoom_)), juce::roundToInt (std::ceil (static_cast<float> (getHeight()) / zoom_)));

    auto area = stage_.getLocalBounds();
    bar_.setBounds (area.removeFromTop (barHeight));
    everyView ([area] (View, juce::Component& c) { c.setBounds (area); });
    if (presets_ != nullptr) presets_->setBounds (area);

    auto bar = bar_.getLocalBounds();
    bar.removeFromLeft (48 + juce::GlyphArrangement::getStringWidthInt (font (17.0f, true).withExtraKerningFactor (0.18f), bar_.name));
    for (auto& [v, tab] : tabs_) tab->setBounds (bar.removeFromLeft (tab->idealWidth()));
    if (output_ != nullptr) output_->setBounds (bar.removeFromRight (284).withTrimmedRight (24).reduced (0, 10));
    stop_.setBounds (bar.withTrimmedLeft (8).withWidth (stop_.idealWidth()).reduced (0, 10));
    if (presetBar_ != nullptr) presetBar_->setBounds (bar.withSizeKeepingCentre (juce::jmin (320, bar.getWidth() - 32), 32));
}

bool Window::keyPressed (const juce::KeyPress& key)
{
    if (listing_)
    {
        if (key != juce::KeyPress (juce::KeyPress::escapeKey)) return false;
        showPresets (false);
        return true;
    }
    return view_ == View::Pedals && pedals_->keyPressed (key); // also when nothing on the board has the keys yet
}

void Window::Bar::paint (juce::Graphics& g)
{
    g.fillAll (colours::dusk);
    g.setColour (colours::line);
    g.fillRect (getLocalBounds().removeFromBottom (1));
    write (g, name, getLocalBounds().toFloat().withTrimmedLeft (24.0f), font (17.0f, true).withExtraKerningFactor (0.18f), colours::frost);
}

} // namespace ui
