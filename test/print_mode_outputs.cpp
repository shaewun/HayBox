// Prints the content of stock_mode_outputs.inc. See mode_outputs.hpp.

#include "mode_outputs.hpp"

#include <stdio.h>

int main() {
    std::vector<GameModeConfig> configs;
    for (const NamedMode &named : make_modes(configs))
        printf("{ \"%s\", 0x%016llXULL },\n", named.name, (unsigned long long)hash_of_outputs(*named.mode));
}
