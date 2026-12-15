#include "PresetManager.h"
#include "ChowMultiTool.h"

namespace state::presets
{
using namespace chowdsp::presets;

constexpr std::string_view presetParamsTag { "preset_params" };
constexpr std::string_view presetWaveshaperStateTag { "ws_state" };

const auto createPresetFromEmbeddedFile = [] (const cmrc::embedded_filesystem& fs,
                                              const std::string& path) -> Preset
{
    const auto presetFile = fs.open (path);
    return { presetFile.begin(), presetFile.size() };
};

std::vector<Preset> PresetManager::getFactoryPresets()
{
    const auto fs = cmrc::presets::get_filesystem();

    std::vector<Preset> factoryPresets;
    factoryPresets.reserve (32);
    for (auto&& entry : fs.iterate_directory (""))
    {
        jassert (entry.is_file());
        jassert (fs.exists (entry.filename()));
        factoryPresets.emplace_back (createPresetFromEmbeddedFile (fs, entry.filename()));
    }

    return factoryPresets;
}

PresetManager::PresetManager (ChowMultiTool& plugin)
    : chowdsp::presets::PresetManager (plugin.getState(), &plugin, ".chowpreset"),
      toolParam (*plugin.getState().params.toolParam)
{
    getPresetTree().treeInserter = &PresetTreeInserters::vendorCategoryInserter;
    saverLoader.savePresetState = [this, &plugin]() -> nlohmann::json
    {
        nlohmann::json state;
        state[presetParamsTag] = saverLoader.savePresetParameters();

        // waveshaper state is stored as a flat list: [name1, value1, name2, value2, ...]
        auto waveshaperExtraState = nlohmann::json::array();
        pfr::for_each_field (*plugin.getState().nonParams.waveshaperExtraState,
                             [&waveshaperExtraState] (const auto& waveshaperStateField)
                             {
                                 waveshaperExtraState.push_back (waveshaperStateField.name);
                                 waveshaperExtraState.push_back (waveshaperStateField.serialize_json());
                             });
        state[presetWaveshaperStateTag] = std::move (waveshaperExtraState);
        return state;
    };
    saverLoader.loadPresetState = [this, &plugin] (const nlohmann::json& state)
    {
        if (state.contains (presetParamsTag))
            saverLoader.loadPresetParameters (state[presetParamsTag]);

        if (state.contains (presetWaveshaperStateTag))
        {
            const auto& waveshaperExtraState = state[presetWaveshaperStateTag];
            std::vector<std::string_view> namesThatHaveBeenDeserialized {};
            if (waveshaperExtraState.is_array() && waveshaperExtraState.size() % 2 == 0)
            {
                for (size_t i = 0; i < waveshaperExtraState.size(); i += 2)
                {
                    const auto& nameDeserial = waveshaperExtraState[i];
                    if (! nameDeserial.is_string())
                        continue;

                    const auto name = nameDeserial.get<std::string_view>();
                    const auto& valueDeserial = waveshaperExtraState[i + 1];
                    pfr::for_each_field (*plugin.getState().nonParams.waveshaperExtraState,
                                         [&name, &valueDeserial, &namesThatHaveBeenDeserialized] (auto& waveshaperStateField)
                                         {
                                             if (name == waveshaperStateField.name)
                                             {
                                                 waveshaperStateField.deserialize_json (valueDeserial);
                                                 namesThatHaveBeenDeserialized.push_back (waveshaperStateField.name);
                                             }
                                         });
                }
            }
            else
            {
                jassertfalse; // state loading error
            }

            // set all un-matched objects to their default values
            pfr::for_each_field (*plugin.getState().nonParams.waveshaperExtraState,
                                 [&namesThatHaveBeenDeserialized] (auto& waveshaperStateField)
                                 {
                                     if (std::find (namesThatHaveBeenDeserialized.begin(), namesThatHaveBeenDeserialized.end(), waveshaperStateField.name)
                                         == namesThatHaveBeenDeserialized.end())
                                         waveshaperStateField.reset();
                                 });
        }
    };

    auto factoryPresets = getFactoryPresets();
    addPresets (std::move (factoryPresets));
    setDefaultPreset (createPresetFromEmbeddedFile (cmrc::presets::get_filesystem(), "Init.chowpreset"));

    presetsSettings.emplace (*this,
                             *pluginSettings,
                             juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                 .getChildFile ("Chowdhury DSP/Presets/ChowMultiTool"));

    loadDefaultPreset();
}

Preset PresetManager::getUserPresetForState (const juce::String& presetName, nlohmann::json&& presetState) const
{
    DBG (presetState.dump());
    const auto toolParamIndex = presetState[presetParamsTag][toolParam.paramID.toStdString()].get<int>();
    if (toolParamIndex == 0)
        return chowdsp::presets::PresetManager::getUserPresetForState (presetName, std::move (presetState));

    return { presetName, userPresetsVendor, std::move (presetState), toolParam.getAllValueStrings()[toolParamIndex] };
}
} // namespace state::presets
