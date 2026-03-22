#pragma once
#include <JuceHeader.h>
#include "BinaryData.h"
#include "PluginProcessor.h"

class NoiseSuppressorEditor : public juce::AudioProcessorEditor
{
public:
    class NoseRingLookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                               float sliderPosProportional, float rotaryStartAngle,
                               float rotaryEndAngle, juce::Slider&) override
        {
            auto area = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height)
                            .reduced (16.0f, 10.0f);
            const float ringDiameter = juce::jmin (area.getWidth(), area.getHeight());
            auto ringBounds = juce::Rectangle<float> (ringDiameter, ringDiameter)
                                  .withCentre ({ area.getCentreX(), area.getCentreY() - 6.0f });

            g.setColour (juce::Colour (0xff8f8f94));
            g.drawEllipse (ringBounds, 5.0f);

            g.setColour (juce::Colour (0x88ffffff));
            juce::Path highlightArc;
            highlightArc.addCentredArc (ringBounds.getCentreX(), ringBounds.getCentreY(),
                                        ringBounds.getWidth() * 0.5f, ringBounds.getHeight() * 0.5f,
                                        0.0f,
                                        juce::MathConstants<float>::pi * 0.10f,
                                        juce::MathConstants<float>::pi * 0.82f, true);
            g.strokePath (highlightArc, juce::PathStrokeType (2.0f));

            const float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
            const float radius = ringBounds.getWidth() * 0.5f - 2.5f;
            auto marker = juce::Point<float> (ringBounds.getCentreX() + std::cos (angle) * radius,
                                              ringBounds.getCentreY() + std::sin (angle) * radius);

            g.setColour (juce::Colour (0xff222226));
            g.fillEllipse (marker.x - 3.0f, marker.y - 3.0f, 6.0f, 6.0f);
        }
    };

    NoiseSuppressorEditor (NoiseSuppressorProcessor& p)
        : AudioProcessorEditor (p), processor (p)
    {
        backgroundImage = juce::ImageCache::getFromMemory (
            BinaryData::background_from_clipboard_png,
            BinaryData::background_from_clipboard_pngSize);

        auto configureKnob = [] (juce::Slider& slider, juce::Label& label, const juce::String& text)
        {
            slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
            slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            label.setText (text, juce::dontSendNotification);
            label.setJustificationType (juce::Justification::centred);
        };

        configureKnob (thresholdSlider, thresholdLabel, "Threshold");
        configureKnob (aggressionSlider, aggressionLabel, "Aggression");
        configureKnob (qualitySlider, qualityLabel, "Quality");

        aggressionSlider.setLookAndFeel (&noseRingLookAndFeel);

        addAndMakeVisible (thresholdSlider);
        addAndMakeVisible (aggressionSlider);
        addAndMakeVisible (qualitySlider);
        addAndMakeVisible (thresholdLabel);
        addAndMakeVisible (aggressionLabel);
        addAndMakeVisible (qualityLabel);
        aggressionLabel.setVisible (false);

        thresholdAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            processor.apvts, "threshold", thresholdSlider);
        aggressionAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            processor.apvts, "aggression", aggressionSlider);
        qualityAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            processor.apvts, "quality", qualitySlider);

        setSize (420, 220);
    }

    ~NoiseSuppressorEditor() override
    {
        aggressionSlider.setLookAndFeel (nullptr);
    }

    void paint (juce::Graphics& g) override
    {
        if (backgroundImage.isValid())
            g.drawImage (backgroundImage, getLocalBounds().toFloat());
        else
            g.fillAll (juce::Colour (0xffe3e3e3));
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        if (! backgroundImage.isValid() || aggressionSliderBounds.isEmpty())
            return;

        auto cover = aggressionSliderBounds
                         .withHeight (juce::roundToInt (aggressionSliderBounds.getHeight() * 0.38f))
                         .getIntersection (getLocalBounds());

        if (cover.isEmpty())
            return;

        const auto bounds = getLocalBounds();
        const float imageW = (float) backgroundImage.getWidth();
        const float imageH = (float) backgroundImage.getHeight();
        const float boundsW = (float) bounds.getWidth();
        const float boundsH = (float) bounds.getHeight();

        auto src = juce::Rectangle<float> (((float) cover.getX() / boundsW) * imageW,
                                           ((float) cover.getY() / boundsH) * imageH,
                                           ((float) cover.getWidth() / boundsW) * imageW,
                                           ((float) cover.getHeight() / boundsH) * imageH);

        g.drawImage (backgroundImage,
                     cover.getX(), cover.getY(), cover.getWidth(), cover.getHeight(),
                     juce::roundToInt (src.getX()), juce::roundToInt (src.getY()),
                     juce::roundToInt (src.getWidth()), juce::roundToInt (src.getHeight()));

        const int connectorX = aggressionSliderBounds.getCentreX();
        const float connectorTop = (float) (aggressionSliderBounds.getY()
            + juce::roundToInt (aggressionSliderBounds.getHeight() * 0.12f));
        const float connectorBottom = (float) (aggressionSliderBounds.getY()
            + juce::roundToInt (aggressionSliderBounds.getHeight() * 0.30f));

        g.setColour (juce::Colour (0xff101010));
        g.drawLine ((float) connectorX, connectorTop, (float) connectorX, connectorBottom, 3.0f);
    }

    void resized() override
    {
        const auto bounds = getLocalBounds();
        const int labelHeight = 18;
        const int cheekSliderWidth = 100;
        const int cheekSliderHeight = 100;
        const int ringSliderWidth = 92;
        const int ringSliderHeight = 92;
        const int horizontalPadding = 4;
        const int bottomPadding = 6;
        const int titleBarBottom = 0;

        auto placeKnob = [&] (juce::Slider& slider, juce::Label& label, float xNorm, float yNorm,
                              int sliderWidth, int sliderHeight, bool labelAbove)
        {
            const int centerX = juce::roundToInt (xNorm * static_cast<float> (bounds.getWidth()));
            const int centerY = juce::roundToInt (yNorm * static_cast<float> (bounds.getHeight()));

            const int x = juce::jlimit (horizontalPadding,
                                        bounds.getWidth() - sliderWidth - horizontalPadding,
                                        centerX - sliderWidth / 2);

            const int minSliderY = labelAbove ? (titleBarBottom + labelHeight + 4) : (titleBarBottom + 4);
            const int maxSliderY = bounds.getHeight() - sliderHeight - bottomPadding;
            const int y = juce::jlimit (minSliderY, maxSliderY, centerY - sliderHeight / 2);

            if (labelAbove)
                label.setBounds (x, y - labelHeight, sliderWidth, labelHeight);
            else
                label.setBounds (x, y + sliderHeight + 2, sliderWidth, labelHeight);

            slider.setBounds (x, y, sliderWidth, sliderHeight);
        };

        placeKnob (thresholdSlider, thresholdLabel, 0.13f, 0.34f, cheekSliderWidth, cheekSliderHeight, true);
        placeKnob (aggressionSlider, aggressionLabel, 0.49f, 0.38f, ringSliderWidth, ringSliderHeight, false);
        placeKnob (qualitySlider, qualityLabel, 0.87f, 0.34f, cheekSliderWidth, cheekSliderHeight, true);

        aggressionSliderBounds = aggressionSlider.getBounds();
    }

private:
    NoiseSuppressorProcessor& processor;
    juce::Image backgroundImage;
    juce::Rectangle<int> aggressionSliderBounds;
    NoseRingLookAndFeel noseRingLookAndFeel;

    juce::Slider thresholdSlider;
    juce::Slider aggressionSlider;
    juce::Slider qualitySlider;

    juce::Label  thresholdLabel;
    juce::Label  aggressionLabel;
    juce::Label  qualityLabel;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> thresholdAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> aggressionAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> qualityAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NoiseSuppressorEditor)
};
