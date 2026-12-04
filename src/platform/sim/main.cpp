// main.cpp (simulator): command-line entry point for host builds.
//
//   pio run -e sim
//   .pio/build/sim/program gallery OUT_DIR    every face, fixed scenarios
//   .pio/build/sim/program script OUT_DIR "KEYS"
//                                             run the real app, pressing
//                                             buttons as scripted (see sim_platform.cpp)
//
// Most people never run this directly: tools/screenshots/render.py does.

#include <stdio.h>
#include <string.h>

#include "sim.h"

int main(int argc, char **argv) {
  if (argc >= 3 && strcmp(argv[1], "gallery") == 0) return liminal::runGallery(argv[2]);
  if (argc >= 4 && strcmp(argv[1], "script") == 0) return liminal::runScript(argv[2], argv[3]);
  fprintf(stderr,
          "usage:\n"
          "  %s gallery OUT_DIR\n"
          "  %s script OUT_DIR \"KEYS\"   (keys: M=menu B=back U=up D=down, w=wait a minute)\n",
          argv[0], argv[0]);
  return 2;
}
