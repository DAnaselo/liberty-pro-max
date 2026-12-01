#include "lightsync_rgb.h"
#include <iostream>
#include <string>

int main() {
  for (std::string command; std::getline(std::cin, command);) {
    using lightsync_rgb::State;
    using lightsync_rgb::Submit;
    if (command == "iv") Submit(true, State{.episode = 0});
    else if (command == "tlad") Submit(true, State{.episode = 1});
    else if (command == "tbogt") Submit(true, State{.episode = 2});
    else if (command == "human") Submit(true, State{.episode = 0, .wanted = 3, .health = 45, .ammo = 50});
    else if (command == "siren") Submit(true, State{.episode = 0, .siren = true});
    else if (command == "off") Submit(false);
    else if (command == "quit") break;
  }
  lightsync_rgb::Stop();
}
