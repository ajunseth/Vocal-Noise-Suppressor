cmake_minimum_required(VERSION 3.22)

project(No1s3Suppr3ss0r VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ============================================================
# Point this at wherever you cloned JUCE
# If you used: git clone https://github.com/juce-framework/JUCE.git C:/JUCE
# then leave this as-is. Otherwise update the path.
# ============================================================
add_subdirectory(C:/JUCE juce)

# ============================================================
# RNNoise (vendored)
# ============================================================
add_library(rnnoise_vendor STATIC
    third_party/rnnoise/src/celt_lpc.c
    third_party/rnnoise/src/denoise.c
    third_party/rnnoise/src/kiss_fft.c
    third_party/rnnoise/src/nnet.c
    third_party/rnnoise/src/nnet_default.c
    third_party/rnnoise/src/parse_lpcnet_weights.c
    third_party/rnnoise/src/pitch.c
    third_party/rnnoise/src/rnn.c
    third_party/rnnoise/src/rnnoise_data.c
    third_party/rnnoise/src/rnnoise_tables.c
)

target_include_directories(rnnoise_vendor PUBLIC
    third_party/rnnoise/include
    third_party/rnnoise/src
)

# ============================================================
# Plugin target
# ============================================================
juce_add_plugin(No1s3Suppr3ss0r

    # Change these to your own name/code
    PLUGIN_MANUFACTURER_CODE four       # 4 chars, capital first
    PLUGIN_CODE n1s3                     # 4 chars, unique per plugin

    FORMATS VST3 Standalone              # Standalone lets you run it without a DAW

    PRODUCT_NAME "Noise Suppressor Theory"
    COMPANY_NAME "AJ"


    # Copy is handled manually in this environment to avoid permission errors.
    COPY_PLUGIN_AFTER_BUILD FALSE
)

juce_add_binary_data(No1s3Assets
    SOURCES
        Source/background_from_clipboard.png
)

# ============================================================
# Source files
# ============================================================
target_sources(No1s3Suppr3ss0r PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.h
)

# ============================================================
# JUCE modules needed
# ============================================================
target_link_libraries(No1s3Suppr3ss0r PRIVATE
    juce::juce_audio_utils      # AudioProcessor, AudioProcessorEditor
    juce::juce_dsp              # juce::dsp::FFT, WindowingFunction
    juce::juce_gui_basics       # Slider, Label, Graphics
    No1s3Assets
    rnnoise_vendor
)

juce_generate_juce_header(No1s3Suppr3ss0r)

# ============================================================
# Recommended compile definitions for plugins
# ============================================================
target_compile_definitions(No1s3Suppr3ss0r PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

# ============================================================
# Test harness executable
# ============================================================
juce_add_console_app(NoiseSuppressorTestHarness
    PRODUCT_NAME "NoiseSuppressorTestHarness"
)

target_sources(NoiseSuppressorTestHarness PRIVATE
    tests/AudioMetrics.h
    tests/AudioMetrics.cpp
    tests/PluginRenderHarness.h
    tests/PluginRenderHarness.cpp
    tests/TestConfig.h
    tests/TestHarnessMain.cpp
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
)

target_include_directories(NoiseSuppressorTestHarness PRIVATE
    Source
    tests
)

target_link_libraries(NoiseSuppressorTestHarness PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_gui_basics
    No1s3Assets
    rnnoise_vendor
)

juce_generate_juce_header(NoiseSuppressorTestHarness)

target_compile_definitions(NoiseSuppressorTestHarness PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)
