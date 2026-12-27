#ifndef _CORE_INPUTMODE_HPP
#define _CORE_INPUTMODE_HPP

#include "remap.hpp"
#include "socd.hpp"
#include "state.hpp"

#include <config.pb.h>

class InputMode {
  public:
    InputMode();
    GameModeConfig *GetConfig();
    void SetConfig(GameModeConfig &config);
    uint64_t RemapButtons(uint64_t physical_buttons) const;
    virtual void UpdateOutputs(const InputState &inputs, OutputState &outputs) = 0;

  protected:
    GameModeConfig *_config = nullptr;

    virtual void HandleSocd(InputState &inputs);
    virtual void HandleRemap(const InputState &original_inputs, InputState &remapped_inputs);

  private:
    socd::SocdState _socd_states[10] = {};
#ifndef __AVR__
    RemapTable _remap_table;
#endif
};

#endif
