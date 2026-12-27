#include "comms/SerialLinkBackend.hpp"

#include "core/Persistence.hpp"

SerialLinkBackend::SerialLinkBackend(
    InputState &inputs,
    InputSource **input_sources,
    size_t input_source_count,
    Config &config,
    const Config &default_config
)
    : CommunicationBackend(inputs, input_sources, input_source_count),
      _viewer(inputs, input_sources, input_source_count),
      _config_manager(inputs, config, default_config, persistence),
      _link(_port, _config_manager) {}

void SerialLinkBackend::AttachBackends(CommunicationBackend **backends, size_t backends_count) {
    _config_manager.AttachBackends(backends, backends_count);
}

void SerialLinkBackend::SendReport() {
    _link.Poll();
    if (_link.PortIsFree()) {
        _viewer.SendReport();
        _link.NoteOtherOutput();
    }
}
