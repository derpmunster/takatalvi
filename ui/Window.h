#pragma once
#include "MemoryBoards.h"
#include "MixView.h"
#include "PedalsView.h"
#include "PlayView.h"
#include "PresetBar.h"
#include "PresetsView.h"
#include "RiffsView.h"

namespace ui {

/** The plugin's window: the four views of the instrument, or the two that an effect needs. It is laid out once,
    for its smallest shape, and everything grows with it. */
class Window final : public juce::AudioProcessorEditor
{
public:
    enum class View { Play, Pedals, Riffs, Mix };

    Window (juce::AudioProcessor&, BoardModel&, const Parts& = {});
    /** Keeps the boards itself. */
    Window (juce::AudioProcessor& p, std::unique_ptr<BoardModel> b) : Window (p, *b) { owned_ = std::move (b); }
    ~Window() override;

    void show (View);
    View view() const noexcept { return view_; }
    /** The list of the presets, over the view that is open. */
    void showPresets (bool);
    bool showsPresets() const noexcept { return listing_; }
    PedalsView& pedals() noexcept { return *pedals_; }
    PlayView* play() noexcept { return play_.get(); }
    RiffsView* riffs() noexcept { return riffs_.get(); }
    MixView& mix() noexcept { return mix_; }
    PresetBar* presetBar() noexcept { return presetBar_.get(); }
    PresetsView* presets() noexcept { return presets_.get(); }
    /** Stops the riff from any other view, and is there only then. */
    TextButton& stopButton() noexcept { return stop_; }
    /** How much larger than drawn everything is. */
    float zoom() const noexcept { return zoom_; }

    void paint (juce::Graphics& g) override { g.fillAll (colours::night); }
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    static constexpr int barHeight = 48, width = PedalsView::minWidth, height = PedalsView::minHeight + barHeight;

private:
    void refresh();
    /** Those that there are, in the order of their tabs. */
    template <typename Function> void everyView (Function&& f)
    {
        if (play_ != nullptr) f (View::Play, *play_);
        f (View::Pedals, *pedals_);
        if (riffs_ != nullptr) f (View::Riffs, *riffs_);
        f (View::Mix, mix_);
    }
    struct Bar final : juce::Component
    {
        void paint (juce::Graphics&) override;
        juce::String name;
    };

    LookAndFeel look_;
    std::unique_ptr<BoardModel> owned_;
    juce::Component stage_;             ///< holds everything, in the units it was drawn in
    Bar bar_;
    std::vector<std::pair<View, std::unique_ptr<TextButton>>> tabs_;
    TextButton stop_ { "Stop", TextButton::Kind::Pill };
    std::unique_ptr<LevelBar> output_;
    std::unique_ptr<PedalsView> pedals_;
    std::unique_ptr<PlayView> play_;    ///< these two only where there is something to play
    std::unique_ptr<RiffsView> riffs_;
    MixView mix_;
    std::unique_ptr<PresetBar> presetBar_;
    std::unique_ptr<PresetsView> presets_;
    bool listing_ = false;
    View view_ = View::Pedals;
    float zoom_ = 1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Window)
};

} // namespace ui
