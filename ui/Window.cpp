#include "Window.h"

namespace ui {

/** What a person set up stays while the host runs, also when it closes the window and opens it again. */
static juce::Point<int>& lastSize() { static juce::Point<int> size { Window::width, Window::height }; return size; }

Window::Window (juce::AudioProcessor& p, BoardModel& boards)
    : AudioProcessorEditor (p), mix_ (p),
      play_ ("Play", "The instrument comes here when its look has been chosen"),
      riffs_ ("Riffs", "Riffs, bass lines and solos come here")
{
    setLookAndFeel (&look_);
    setOpaque (true);
    setTitle (p.getName());
    addAndMakeVisible (stage_);
    stage_.setInterceptsMouseClicks (false, true);

    pedals_ = std::make_unique<PedalsView> (boards);
    for (auto* v : std::initializer_list<juce::Component*> { &play_, pedals_.get(), &riffs_, &mix_ }) stage_.addChildComponent (v);

    bar_.name = p.getName().toUpperCase();
    stage_.addAndMakeVisible (bar_);
    const auto addTab = [this] (View v, const char* name)
    {
        auto tab = std::make_unique<TextButton> (name, TextButton::Kind::Tab);
        tab->onClick = [this, v] { show (v); };
        bar_.addAndMakeVisible (*tab);
        tabs_.emplace_back (v, std::move (tab));
    };
    // An effect has no strings to play and no riffs.
    const bool instrument = boards.hasBoard (tkt::BoardKind::Bass);
    if (instrument) addTab (View::Play, "Play");
    addTab (View::Pedals, "Pedals");
    if (instrument) addTab (View::Riffs, "Riffs");
    addTab (View::Mix, "Mix");

    for (auto* each : p.getParameters())
        if (auto* own = dynamic_cast<juce::RangedAudioParameter*> (each); own != nullptr && own->paramID == "output_gain")
        {
            output_ = std::make_unique<LevelBar> (*own);
            bar_.addAndMakeVisible (*output_);
        }

    show (View::Pedals);
    const auto size = lastSize(); // before the limits below set their own
    setResizable (true, true);
    setResizeLimits (900, 560, width * 5 / 2, height * 5 / 2);
    setSize (size.x, size.y);
}

Window::~Window() { setLookAndFeel (nullptr); }

void Window::show (View v)
{
    view_ = v;
    for (auto& [each, tab] : tabs_) tab->setToggleState (each == v, juce::dontSendNotification);
    play_.setVisible (v == View::Play);
    pedals_->setVisible (v == View::Pedals);
    riffs_.setVisible (v == View::Riffs);
    mix_.setVisible (v == View::Mix);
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
    for (auto* v : std::initializer_list<juce::Component*> { &play_, pedals_.get(), &riffs_, &mix_ }) v->setBounds (area);

    auto bar = bar_.getLocalBounds();
    bar.removeFromLeft (48 + juce::GlyphArrangement::getStringWidthInt (font (17.0f, true).withExtraKerningFactor (0.18f), bar_.name));
    for (auto& [v, tab] : tabs_) tab->setBounds (bar.removeFromLeft (tab->idealWidth()));
    if (output_ != nullptr) output_->setBounds (bar.removeFromRight (284).withTrimmedRight (24).reduced (0, 10));
}

bool Window::keyPressed (const juce::KeyPress& key)
{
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
