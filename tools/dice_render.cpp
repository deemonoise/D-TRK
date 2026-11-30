// Native audit entry point. Link with the core library from the PlatformIO native build.
#include "dice.h"
#include "dice_library.h"
#include "render.h"
#include "wav.h"
#include "../src/ui/dice_dialog_state.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <vector>

using namespace mt;

int main(int argc, char** argv) {
  if (argc < 4) {
    std::fprintf(stderr, "Usage: dice_render STYLE SEED OUTPUT.wav [track mask]\n"
                        "  [--midi-library PATH [--midi-primary LABEL] [--midi-harmony LABEL]]\n");
    return 2;
  }
  const char* libraryPath = nullptr;
  const char* primary = nullptr;
  const char* harmony = nullptr;
  int firstFlag = 4;
  uint16_t tracksMask = 0xffff;
  if (argc > 4 && std::strncmp(argv[4], "--", 2) != 0) {
    char* end = nullptr;
    const auto value = std::strtoul(argv[4], &end, 0);
    if (end == argv[4] || *end || value > 0xffff) {
      std::fprintf(stderr, "Invalid track mask\n");
      return 2;
    }
    tracksMask = static_cast<uint16_t>(value);
    ++firstFlag;
  }
  for (int i = firstFlag; i < argc; i += 2) {
    if (i + 1 == argc) {
      std::fprintf(stderr, "Missing value for %s\n", argv[i]);
      return 2;
    }
    if (std::strcmp(argv[i], "--midi-library") == 0) libraryPath = argv[i + 1];
    else if (std::strcmp(argv[i], "--midi-primary") == 0) primary = argv[i + 1];
    else if (std::strcmp(argv[i], "--midi-harmony") == 0) harmony = argv[i + 1];
    else {
      std::fprintf(stderr, "Unknown option %s\n", argv[i]);
      return 2;
    }
  }
  if ((primary || harmony) && !libraryPath) {
    std::fprintf(stderr, "MIDI phrase labels require --midi-library\n");
    return 2;
  }
  ui::dice_dialog::Prefs prefs;
  bool found = false;
  for (int group = 0; group < diceGenreCount(); ++group)
    for (int style = 0; style < diceStyleCount(group); ++style)
      if (std::strcmp(diceStyleName(group, style), argv[1]) == 0) {
        prefs.genre = group;
        prefs.style = style;
        found = true;
      }
  if (!found) return 2;
  const auto seed = static_cast<uint32_t>(std::strtoul(argv[2], nullptr, 10));
  static Project project;
  static DiceSnap draft;
  project.reset();
  std::vector<uint8_t> libraryBytes;
  std::unique_ptr<DiceMidiLibrary> library;
  if (libraryPath) {
    std::ifstream file(libraryPath, std::ios::binary | std::ios::ate);
    const std::streamoff size = file.tellg();
    if (size <= 0 || size > kDiceLibraryMaxBytes) {
      std::fprintf(stderr, "Cannot read the MIDI library, or it exceeds the size limit\n");
      return 2;
    }
    libraryBytes.resize(static_cast<size_t>(size));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(libraryBytes.data()), size)) {
      std::fprintf(stderr, "Cannot read the MIDI library\n");
      return 2;
    }
    library = std::make_unique<DiceMidiLibrary>(libraryBytes.data(), libraryBytes.size());
    if (!library->valid()) {
      std::fprintf(stderr, "Invalid Dice MIDI library\n");
      return 2;
    }
  }
  auto options = ui::dice_dialog::options(prefs);
  options.midiPrimary = primary;
  options.midiHarmony = harmony;
  const auto result = diceDraft(project, options, 0, seed, draft, 0, library.get());
  if (result.missingMask || result.written != 63 || diceApply(project, draft) != (kDiceAll | kDiceSong)) {
    std::fprintf(stderr, "Dice did not write six tracks and song (written %u, missing %u)\n",
                 unsigned(result.written), unsigned(result.missingMask));
    return 3;
  }
  std::printf("%s | seed %u | take %u | %u BPM | key %u %s\n", argv[1], seed,
              unsigned(result.variant + 1), unsigned(project.bpm), project.scaleRoot,
              scaleName(ScaleType(project.scaleType)));
  if (library)
    std::printf("MIDI roles 0x%02x | approximated 0x%02x\n",
                unsigned(result.midiMask), unsigned(result.midiApproxMask));
  uint64_t at = 0, beats = 0;
  for (int slot = 0; slot < project.songLen; ++slot) {
    const int index = project.song[slot];
    std::printf("%2d %.3fs bar %llu P%02d %s\n", slot + 1, at / 1e6, beats / (4 * kPpqn) + 1,
                index + 1, project.patterns[index].name);
    at += passUs(project, index);
    beats += passTicks(project, index);
  }
  for (int role = 0; role < kDiceRoles; ++role)
    std::printf("T%d %s\n", role + 1, project.tracks[role].name);

  auto synth = std::make_unique<Synth>(project);
  static int16_t delay[2 * kSynthRate];
  static float reverb[Reverb::kBufLen];
  synth->setDelayBuffer(delay, 2 * kSynthRate);
  synth->setReverbBuffer(reverb, Reverb::kBufLen);
  RenderSpec spec;
  spec.mode = RenderSpec::Mode::Song;
  spec.maxSlots = project.songLen;
  spec.tailBlocks = 1300;
  spec.tracksMask = tracksMask;
  OfflineRender::Guard guard(project);
  OfflineRender render(project, *synth, spec);
  std::unique_ptr<FILE, int (*)(FILE*)> file(std::fopen(argv[3], "wb"), std::fclose);
  if (!file) return 4;
  uint8_t header[kWavPcmHeaderBytes];
  wavHeaderPcm(header, render.blocksTotal() * Synth::kBlock, kSynthRate, 2, 16);
  if (std::fwrite(header, 1, sizeof(header), file.get()) != sizeof(header)) return 4;
  int16_t left[Synth::kBlock], right[Synth::kBlock], output[2 * Synth::kBlock];
  while (render.renderBlock(left, right)) {
    for (int i = 0; i < Synth::kBlock; ++i) {
      output[2 * i] = left[i];
      output[2 * i + 1] = right[i];
    }
    if (std::fwrite(output, sizeof(output), 1, file.get()) != 1) return 4;
  }
  if (std::fflush(file.get()) != 0) return 4;
  std::printf("Peak %d, clips %u\n", render.peak(), render.clips());
  return render.clips() ? 5 : 0;
}
