#pragma once

#include "core/CommunicationBackend.hpp"

// Stand in for the backends that need USB or console hardware, so that the real backend_init.cpp can
// choose between them.
#define FAKE_BACKEND(name, id)                                                                     \
    class name : public CommunicationBackend {                                                     \
      public:                                                                                      \
        name(InputState &inputs, InputSource **sources, size_t count, int = 0, int = 0, int = 0)   \
            : CommunicationBackend(inputs, sources, count) {}                                      \
        static void RegisterDescriptor() {}                                                        \
        CommunicationBackendId BackendId() { return id; }                                          \
        void SendReport() { UpdateOutputs(); }                                                     \
    };

FAKE_BACKEND(DInputBackend, COMMS_BACKEND_DINPUT)
FAKE_BACKEND(XInputBackend, COMMS_BACKEND_XINPUT)
FAKE_BACKEND(GamecubeBackend, COMMS_BACKEND_GAMECUBE)
FAKE_BACKEND(N64Backend, COMMS_BACKEND_N64)
FAKE_BACKEND(NesBackend, COMMS_BACKEND_NES)
FAKE_BACKEND(SnesBackend, COMMS_BACKEND_SNES)
FAKE_BACKEND(NintendoSwitchBackend, COMMS_BACKEND_NINTENDO_SWITCH)
